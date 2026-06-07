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
    //
    // result == nullptr 表示"本轮 Task 中止"——可能是用户取消、可能是设备
    // 断联。disconnect 标志专门区分后者，让 DM 在断联场景下主动释放自己
    // 持有的弱锁（防"协程未起 / 已退、但外部仍持锁"的边角）。
    using ResultCb = void (*)(void *user, std::unique_ptr<ResultT>, bool disconnect);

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

    // ════════════════════════════════════════════════════════════
    // 1. Handle 访问 — 取代过去的 connectToDevice / disconnectFromDevice /
    //    rawSend 三个 pass-through。Handle 的对应方法都是 const，外部拿到
    //    const ref 即可调全套：device.handle().connectToDevice(p) /
    //    .disconnectFromDevice() / .send(d)。
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] const HandleT &handle() const { return handle_; }

    // ════════════════════════════════════════════════════════════
    // 2. Task                             [主]
    //
    // 同一时刻只有一个 plan 在飞（RUNManager 单调度）。
    // startRun 在 plan 正在飞时调，旧 plan 的半填 Result 会被静默丢弃。
    // ════════════════════════════════════════════════════════════

    // "设备未连接" 检查已上移到 DeviceManager::tryLockXXX——拿锁时就拒绝；
    // 拿到锁后才出现的断联通过 handleConnChanged → finishRun(nullptr) 上抛，
    // 协程收到 null 后自行 releaseLockXXX 收尾。本函数不再判 isOpen。
    [[nodiscard]] bool startRun(std::shared_ptr<const PlanT> plan)
    {
        if (!plan)
        {
            statusBar_.showMessage("Plan 为空，无法启动运行计划");
            return false;
        }
        cachedPlan_.store(plan);
        onResendTimeout();
        return true;
    }

    // [主] 本轮 Task 收尾——把"停状态机"和"上抛结果"合二为一。
    //
    // 合并理由：两件事本就同时发生。任何一次任务终止（正常完成 / 取消 /
    // 断联），状态机都该停；同时也有"上抛什么"的决定（result 或 nullptr）。
    // 让调用方一句 finishRun(x, d) 表达"本轮结束、把 x 报上去、是否断联"。
    //
    // 调用路径：
    //   · worker accumulateFn 满包  → finishRun(result, false)   自然完成
    //   · handleConnChanged(false) → finishRun(nullptr, true)   断联
    //   · DM::releaseLockXXX        → finishRun(nullptr, false)  受控释放
    //
    // result == nullptr 时往硬件推一条 PlanT::buildStopCommand()——PTZ 是
    // PelcoD Stop 帧，DAQ 暂为空。这是"软件状态机停 + 硬件状态停"两边一致。
    // handle_.send 在断联状态下会失败，但是 silent，无副作用。
    //
    // 幂等：多次连续调用安全（timer.stop / store({}) / store(idleFn) 都幂等）。
    // 半填 result_ 不主动清：下次 startRun 的 initFn 会覆盖；
    // 若再无 startRun，~DeviceBase 的 unique_ptr 兜底释放。
    void finishRun(std::unique_ptr<ResultT> result, bool disconnect)
    {
        resendTimer_.stop();
        cachedPlan_.store(std::shared_ptr<const PlanT>{});
        feedFn_.store(&idleFn, std::memory_order_release);
        if (!result)
            handle_.send(PlanT::buildStopCommand());
        if (resultCb_)
            resultCb_(resultCbUser_, std::move(result), disconnect);
        // resultCb_ 未注入时（启动初期 / 离线测试）result 在此处随作用域销毁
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
            QMetaObject::invokeMethod(self, &DeviceBase::finishRun,
                                      Qt::QueuedConnection,
                                      std::move(self->result_), false);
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
    //      到这里时已经在主线程；可以安全 finishRun（resendTimer_ 同线程）。
    //
    //      断开 = 上抛 nullptr：跟 result 通道复用，不再设独立的"取消"信号。
    //      上层（DM/Lock）若有协程在等，deliverResult(nullptr) 唤醒它；
    //      await_resume 自然返回 nullptr。connect 事件不上抛——已连成功也
    //      没什么"上层应该立刻响应"的语义，状态栏由 Handle 自己写。
    void handleConnChanged(bool connected)
    {
        // 断联：finishRun(nullptr, true) ——既停状态机、又通知 DM "是断联引发的"，
        // 让 DM 主动释放自己持有的弱锁（防"协程未起 / 已退、但锁还浮着"）。
        // 重连：不主动清——上一次断联已经走过 finishRun，状态机本就干净。
        if (connected)
        {
            return;
        }
        finishRun(nullptr, true);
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
    // 注：Q_OBJECT 保留是为 QObject 元对象机制（parent-child / 跨线程 invokeMethod）。
    // 当前没有自定义 signals/slots——connectionChanged 已并入 resultCb_ 通道。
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
};
