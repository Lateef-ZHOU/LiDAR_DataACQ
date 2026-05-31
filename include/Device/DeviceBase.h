#pragma once
#include <atomic>
#include <memory>
#include <QMetaObject>
#include <QObject>
#include <QTimer>
#include "HandleBase.h"
#include "Protocol/PelcoD.h"
#include "Device/TaskBase.h"

// ============================================================
// DeviceBase<HandleT, PlanT> — 设备模板基类
//
// ── 线程纪律（严格遵守）──────────────────────────────
//   · 主线程函数 / 成员：仅主线程使用       — 标记 [主]
//   · worker 线程函数 / 成员：仅 worker 线程 — 标记 [worker]
//
// ── 线程通信非对称 ─────────────────────────────────────
//   worker → 主：invokeMethod（主是 Qt 事件循环，随便投）
//   主 → worker：atomic FeedFn（worker 是 pcap_loop / readyRead 回调，
//                              无事件循环，只能偷改流水线分支）
//
//   推论：
//   · result_ 由 worker 独占（主无法投递任务，强行共享会要锁）
//   · resendTimer_ 主独占（worker hop 回来改）
//   · feedFn_ 主线程写、worker 读，必须 atomic + lock-free
//   · cachedPlan_ 主线程写、worker initFn 读 1 次（取 Plan 烤 Result
//     的 criteria）—— 类型 shared_ptr<const PlanT>，atomic_load/store；
//     局部 shared_ptr 延寿，Plan 只读，多线程安全
//
// ── 数据流（状态机）─────────────────────────────────────
//   主线程 startRun → feedFn_ = initFn (atomic store)
//                         │
//                         ▼
//   worker 拿到包 → 走 feedFn_ 当前函数：
//     initFn      : plan->makeResult() 烤入 criteria，切 accumulate，处理本包
//     accumulateFn: result_->feed(data)；满则 invokeMethod hop + 切回 idle
//     idleFn      : 丢包（stop 路径也走这个）
//
//   accumulateFn 满包 (worker) → invokeMethod 投到主线程 doFinishOnMain
//   doFinishOnMain (主)        → 停 timer + 清 cachedPlan_ + emit 子类 signal
//
// ── Result 契约 ────────────────────────────────────────
//   继承 ResultBase（virtual feed / isComplete + protected QByteArray 存储）
// ============================================================

template <typename HandleT, typename PlanT>
class DeviceBase : public QObject
{
public:
    using ParamType = typename HandleT::ParamType;
    using ResultT = typename PlanT::ResultType;
    using FeedFn = void (*)(DeviceBase *, const QByteArray &);

    // [主] Result 上传回调：worker → 主 hop 后由 DeviceBase 调用。
    // C 风格 (void *user, payload) 签名，跟 HandleBase::DataCallback 对齐：
    // 约定由 RUNManager 提供 static 方法 + 实例指针，构造时注入；
    // 鉴权 / 路由 / 协程唤醒等都在 RUNManager 那侧统一接管。
    // 函数指针够用：零开销、无类型擦除；user 让 RUNManager 不必单例。
    using ResultCb = void (*)(void *user, std::unique_ptr<ResultT>);

    static_assert(std::atomic<FeedFn>::is_always_lock_free,
                  "FeedFn 原子操作必须 lock-free（普通函数指针通常 1 word，应自动满足）");

    explicit DeviceBase(const AppStatusBar &statusBar,
                        QObject *parent = nullptr,
                        ResultCb resultCb = nullptr,
                        void *resultCbUser = nullptr)
        : QObject(parent), statusBar_(statusBar),
          resultCb_(resultCb), resultCbUser_(resultCbUser),
          handle_(statusBar, &DeviceBase::onDataStatic, this)
    {
        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &DeviceBase::onResendTimeout);
        // Handle 连接变更 → Device 处理；AutoConnection 跨线程自动 queued
        connect(&handle_, &HandleT::connectionChanged,
                this, &DeviceBase::handleConnChanged);
    }

    // ── 连接状态变更（向上虚信号）──────────────────────────
    // 派生 Device（SerialDevice / PcapDevice）用 `signals: ... override`
    // 把这个纯虚改成 Qt 信号。DeviceBase 是模板，不能 Q_OBJECT，
    // 所以靠虚分派绕到派生类 moc 生成的 signal body。
    virtual void connectionChanged(bool connected) = 0;

    // ════════════════════════════════════════════════════════════
    // 1. 设备连接 / 断联（幂等）          [主]
    // ════════════════════════════════════════════════════════════

    void connectToDevice(const ParamType &params) { handle_.connectToDevice(params); }
    void disconnectFromDevice() { handle_.disconnectFromDevice(); }

    // ════════════════════════════════════════════════════════════
    // 2. rawSend                          [主]
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool rawSend(const QByteArray &data) const
    {
        return handle_.send(data);
    }

    // ════════════════════════════════════════════════════════════
    // 3. Task                             [主]
    //
    // 同一时刻只有一个 plan 在飞（RUNManager 单调度）。
    // startRun 在 plan 正在飞时调，旧 plan 的半填 Result 会被静默丢弃。
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool startRun(std::shared_ptr<const PlanT> plan)
    {
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法启动运行计划");
            return false;
        }
        if (!plan)
        {
            statusBar_.showMessage("Plan 为空，无法启动运行计划");
            return false;
        }
        cachedPlan_.store(plan);
        feedFn_.store(&initFn, std::memory_order_release);
        const bool sendOk = handle_.send(plan->buildCommand());
        resendTimer_.start(plan->expectedDurationMs());
        return sendOk;
    }

    void stopRun()
    {
        resendTimer_.stop();
        cachedPlan_.store(std::shared_ptr<const PlanT>{});
        feedFn_.store(&idleFn, std::memory_order_release);
        // 半填 result_ 不主动清：下次 startRun 的 initFn 会覆盖；
        // 若再无 startRun，~DeviceBase 的 unique_ptr 兜底释放
    }

protected:
    // ── 子类可见的唯一基类成员：状态栏（实时反馈用）─────
    const AppStatusBar &statusBar_;

private:
    HandleT handle_;

    // ── [仅 worker] ─────────────────────────────────────
    std::unique_ptr<ResultT> result_;

    // ── [跨线程：原子] ──────────────────────────────────
    std::atomic<FeedFn> feedFn_{&idleFn};

    // ── 基类 FeedFn 槽（worker 流水线，子类无需也不应触碰）

    // [worker] 当前无任务，丢包
    static void idleFn(DeviceBase *, const QByteArray &) {}

    // [worker] 起新 Result，切 accumulate，本包顺手处理
    //
    // 唯一访问 cachedPlan_ 的 worker 函数：atomic_load 一次到栈上局部，
    // 局部 shared_ptr 自动延寿，即使主同时 reset 也安全。
    static void initFn(DeviceBase *self, const QByteArray &raw)
    {
        auto plan = self->cachedPlan_.load();
        if (!plan)
        {
            self->feedFn_.store(&idleFn, std::memory_order_release);
            return;
        }
        self->result_ = plan->makeResult(); // 把 criteria 烤进 Result
        self->feedFn_.store(&accumulateFn, std::memory_order_release);
        accumulateFn(self, raw);
    }

    // [worker] 喂入；满则 hop 回主线程做善后 + 切回 idle
    //
    // hop 走的是普通成员函数调用（QMetaObject::invokeMethod functor 形），
    // 不是 signal/slot，所以可以直接搬 unique_ptr —— Qt 6 的 functor 形
    // invokeMethod 支持 move-only 参数。最终上抛给 RUNManager 的回调
    // 也是普通函数指针签名（unique_ptr<ResultT>），全程没有 Qt signal 边界。
    //
    // RAII 收益：万一 invokeMethod 排队失败（目标对象已死等），
    // 裸指针会泄漏；unique_ptr 兜底释放。
    static void accumulateFn(DeviceBase *self, const QByteArray &raw)
    {
        if (self->result_->feed(raw))
        {
            QMetaObject::invokeMethod(self, &DeviceBase::doFinishOnMain,
                                      Qt::QueuedConnection,
                                      std::move(self->result_));
            self->feedFn_.store(&idleFn, std::memory_order_release);
        }
    }

    // [worker] Handle 回调入口；按 feedFn_ 分发
    static void onDataStatic(void *user, const QByteArray &data)
    {
        auto *self = static_cast<DeviceBase *>(user);
        // 始终调虚钩子（如 PTZ 状态栏实时更新），独立于 Plan 状态
        self->onDataReceived(data);
        self->feedFn_.load(std::memory_order_acquire)(self, data);
    }

    // [worker] 子类可重写——NVI 模式，私有虚函数允许 override
    virtual void onDataReceived(const QByteArray &) {}

    // [主] Handle::connectionChanged 信号槽。AutoConnection 自动 queued，
    //      到这里时已经在主线程；可以安全 stopRun（resendTimer_ 同线程）。
    //      之后转发给上层：虚分派到派生 Device 的 connectionChanged 信号。
    void handleConnChanged(bool connected)
    {
        stopRun();
        connectionChanged(connected);
    }

    // [主] 停 timer + 清 cachedPlan_ + 上抛给 RUNManager（注入的 static 回调）
    void doFinishOnMain(std::unique_ptr<ResultT> result)
    {
        resendTimer_.stop();
        cachedPlan_.reset();
        if (resultCb_)
            resultCb_(resultCbUser_, std::move(result));
        // resultCb_ 未注入时（如启动初期 / 离线测试）result 在此处随作用域销毁
    }

    // [主] 超时未完成 — 让 worker 下一包重新起 Result + 重发命令
    void onResendTimeout()
    {
        auto plan = cachedPlan_.load();
        if (!plan)
            return;
        feedFn_.store(&initFn, std::memory_order_release);
        handle_.send(plan->buildCommand());
        resendTimer_.start(plan->expectedDurationMs());
    }

    // [主写 + worker initFn 读]：shared_ptr<const PlanT>
    // std::atomic<shared_ptr> 同步；Plan 是 const，worker 只读
    std::atomic<std::shared_ptr<const PlanT>> cachedPlan_;
    QTimer resendTimer_; // [仅主]

    // [仅主] RUNManager 注入的上抛回调 + user 指针；构造后只读，无需 atomic
    ResultCb resultCb_;
    void *resultCbUser_;
};

// ============================================================
// SerialDevice — 串口 / 云台
// ============================================================
class SerialDevice : public DeviceBase<SerialHandle, PTZTask>
{
    Q_OBJECT

public:
    using DeviceBase::DeviceBase;

    // ── PTZ 非 Plan 类指令（preset / 查询）────────────────
    // 业务上由 AppWindow 透过 rawSend 直接发，不走 startRun 状态机
    [[nodiscard]] static QByteArray buildPresetting(const quint8 preset, const bool setFlag)
    {
        return PelcoD::makeFrame(setFlag ? 0x03 : 0x07, 0x00, preset, 0);
    }
    [[nodiscard]] static QByteArray buildQueryLongitude()
    {
        return PelcoD::makeFrame(0x51, 0x00, 0x00, 0x52);
    }
    [[nodiscard]] static QByteArray buildQueryLatitude()
    {
        return PelcoD::makeFrame(0x53, 0x00, 0x00, 0x54);
    }

signals:
    void connectionChanged(bool connected) override;

private:
    // [worker] 实时状态栏更新——独立于 Plan 流程，每包都跑
    // AppStatusBar 的 setter 是 signal，自动 hop 到主线程，跨线程安全
    // 字节解析委托给 PTZResult 静态方法，Device 不持有任何布局知识
    void onDataReceived(const QByteArray &raw) override
    {
        if (!PTZResult::hasCurrent(raw))
            return;
        statusBar_.setPTZReceiveStatus(PTZResult::curLon(raw), PTZResult::curLat(raw));
    }
};

// ============================================================
// PcapDevice — 数采
// ============================================================
class PcapDevice : public DeviceBase<PcapHandle, DAQTask>
{
    Q_OBJECT

public:
    using DeviceBase::DeviceBase;

    [[nodiscard]] static QByteArray buildParamsGain(const quint16 gain)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x02));
        p.append(static_cast<char>(gain >> 8 & 0xFF));
        p.append(static_cast<char>(gain & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsMaxValue(const quint16 maxValue)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x03));
        p.append(static_cast<char>(maxValue >> 8 & 0xFF));
        p.append(static_cast<char>(maxValue & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsDuration(const quint16 durationSec)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x04));
        p.append(static_cast<char>(durationSec >> 8 & 0xFF));
        p.append(static_cast<char>(durationSec & 0xFF));
        return p;
    }

signals:
    void connectionChanged(bool connected) override;
};
