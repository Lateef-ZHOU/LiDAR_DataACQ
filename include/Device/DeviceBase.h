#pragma once
#include <atomic>
#include <memory>
#include <QObject>
#include <QTimer>
#include "HandleBase.h"
#include "RUNManager/RunPlan.h"
#include "PTZ/PTZStaticToolkit.h"

// ============================================================
// DeviceBase<HandleT, PlanT> — 设备模板基类
//
// ── 线程纪律（严格遵守）──────────────────────────────
//   · 主线程函数 / 成员：仅主线程使用       — 标记 [主]
//   · worker 线程函数 / 成员：仅 worker 线程 — 标记 [worker]
//   · 跨线程变量：必须是简单类型 + std::atomic 包装
//
// ── 数据流（无锁，状态机驱动）─────────────────────────
//   主线程 startRun → feedFn_ = initFn_  (atomic store)
//                            │
//                            ▼
//   worker 拿到包 → 走 feedFn_ 当前函数：
//     initFn   : make_unique<Result>，切到 accumulate，并处理本包
//     accumulate: result_->feed(data)；满则 emit signal + 切回 idle
//     idle     : 丢包
//     cleanup  : 释放 result_，切回 idle（stop 路径用）
//
//   主线程 onResendTimeout → feedFn_ = initFn_（worker 下一包重新起 Result）
//
// ── 关键不变量 ─────────────────────────────────────────
//   · result_ 仅 worker 线程访问；其所有权要么在 worker，要么已 release 到 Qt 信号
//   · 主线程从不读写 result_，只通过 atomic 修改 feedFn_ 间接驱动 worker
//   · resendTimer_ / currentCommands_ / currentDurationMs_ 仅主线程访问
// ============================================================

template <typename HandleT, typename PlanT>
class DeviceBase : public QObject
{
public:
    using ParamType = typename HandleT::ParamType;
    using ResultT = typename PlanT::ResultType;
    using FeedFn = void (*)(DeviceBase *, const QByteArray &);

    static_assert(std::atomic<FeedFn>::is_always_lock_free,
                  "FeedFn 原子操作必须 lock-free（普通函数指针通常 1 word，应自动满足）");

    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar),
          handle_(statusBar, &DeviceBase::onDataStatic, this)
    {
        // [主] 一次性注册 Result* metatype，跨线程信号需要
        static const bool registered = []
        {
            qRegisterMetaType<PTZResult *>();
            qRegisterMetaType<DAQResult *>();
            return true;
        }();
        (void)registered;

        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &DeviceBase::onResendTimeout);
    }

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
    // 3. RunPlan                          [主]
    //
    // 调用方约定：同一时刻只有一个 plan 在飞（RUNManager 单调度）。
    // startRun 在 plan 正在飞时调，旧 plan 的半填 Result 会被静默丢弃。
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool startRun(PlanT plan)
    {
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法启动运行计划");
            return false;
        }
        if (!initFn_)
        {
            statusBar_.showMessage("Device 未注册 initFn —— 子类 ctor 应调用 setInitFn");
            return false;
        }
        currentCommands_ = plan.buildCommand();
        currentDurationMs_ = plan.expectedDurationMs();
        feedFn_.store(initFn_, std::memory_order_release);
        const bool sendOk = handle_.send(currentCommands_);
        resendTimer_.start(currentDurationMs_);
        return sendOk;
    }

    void stopRun()
    {
        resendTimer_.stop();
        feedFn_.store(&cleanupFn, std::memory_order_release);
        // 真正的 result_.reset() 由 worker 下一包触发 cleanupFn 执行
        // 如果设备已无包入栈，半填 Result 留待 ~DeviceBase 兜底释放
    }

protected:
    const AppStatusBar &statusBar_;
    HandleT handle_;

    // ── 子类在 ctor 中注册自己的 initFn ─────────────────
    void setInitFn(const FeedFn fn) { initFn_ = fn; }

    // ── [仅 worker] 子类的 accumulate 访问此成员 ────────
    std::unique_ptr<ResultT> result_;

    // ── [跨线程：原子] 当前 worker 行为槽 ───────────────
    std::atomic<FeedFn> feedFn_{&idleFn};

    // ── 基类提供的 Fn 槽 ────────────────────────────────

    // [worker] 当前无任务，丢包
    static void idleFn(DeviceBase *, const QByteArray &) {}

    // [worker] 丢弃半填 Result，回到 idle
    static void cleanupFn(DeviceBase *self, const QByteArray &)
    {
        self->result_.reset();
        self->feedFn_.store(&idleFn, std::memory_order_release);
    }

private:
    // [worker] Handle 回调入口；按 feedFn_ 分发
    static void onDataStatic(void *user, const QByteArray &data)
    {
        auto *self = static_cast<DeviceBase *>(user);
        // 始终调虚钩子（如 PTZ 状态栏实时更新），独立于 Plan 状态
        self->onDataReceived(data);
        self->feedFn_.load(std::memory_order_acquire)(self, data);
    }

    // [worker] 子类可重写——独立于 feedFn_，每个包都触发
    virtual void onDataReceived(const QByteArray &) {}

    // [主] 超时未完成 — 让 worker 下一包重新起 Result + 重发命令
    void onResendTimeout()
    {
        if (!initFn_)
            return;
        feedFn_.store(initFn_, std::memory_order_release);
        handle_.send(currentCommands_);
        resendTimer_.start(currentDurationMs_);
    }

    QList<QByteArray> currentCommands_;  // [仅主]
    int currentDurationMs_{0};            // [仅主]
    FeedFn initFn_{nullptr};              // [仅主：子类构造时设]
    QTimer resendTimer_;                  // [仅主]
};

// ============================================================
// SerialDevice — 串口 / 云台
// ============================================================
class SerialDevice : public DeviceBase<SerialHandle, PTZRunPlan>
{
    Q_OBJECT

public:
    explicit SerialDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent)
    {
        setInitFn(&SerialDevice::ptzInit);
    }

signals:
    void resultReady(PTZResult *result);

private:
    // [worker] 实时状态栏更新——独立于 Plan 流程，每包都跑
    // AppStatusBar 的 setter 是 signal，会自动 hop 到主线程，跨线程安全
    void onDataReceived(const QByteArray &raw) override
    {
        if (raw.size() < static_cast<int>(2 * sizeof(double)))
            return;
        const auto *angles = reinterpret_cast<const double *>(raw.constData());
        statusBar_.setPTZReceiveStatus(angles[0], angles[1]);
    }

    // [worker] 起新 PTZResult，切到 accumulate，本包顺手处理
    static void ptzInit(DeviceBase *base, const QByteArray &raw)
    {
        auto *self = static_cast<SerialDevice *>(base);
        self->result_ = std::make_unique<PTZResult>();
        self->feedFn_.store(&ptzAccumulate, std::memory_order_release);
        ptzAccumulate(self, raw);
    }

    // [worker] 喂入数据；若完成则 emit + release，切回 idle
    static void ptzAccumulate(DeviceBase *base, const QByteArray &raw)
    {
        auto *self = static_cast<SerialDevice *>(base);
        self->result_->feed(raw);
        if (self->result_->isComplete())
        {
            emit self->resultReady(self->result_.release());
            self->feedFn_.store(&idleFn, std::memory_order_release);
        }
    }
};

// ============================================================
// PcapDevice — 数采
// ============================================================
class PcapDevice : public DeviceBase<PcapHandle, DAQRunPlan>
{
    Q_OBJECT

public:
    explicit PcapDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent)
    {
        setInitFn(&PcapDevice::daqInit);
    }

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
    void resultReady(DAQResult *result);

private:
    // [worker] 起新 DAQResult，切到 accumulate，本包顺手处理
    static void daqInit(DeviceBase *base, const QByteArray &raw)
    {
        auto *self = static_cast<PcapDevice *>(base);
        self->result_ = std::make_unique<DAQResult>();
        self->feedFn_.store(&daqAccumulate, std::memory_order_release);
        daqAccumulate(self, raw);
    }

    // [worker] 累积 rawFrame；满则 emit + release，切回 idle
    static void daqAccumulate(DeviceBase *base, const QByteArray &raw)
    {
        auto *self = static_cast<PcapDevice *>(base);
        self->result_->append(raw);
        if (self->result_->isComplete())
        {
            emit self->resultReady(self->result_.release());
            self->feedFn_.store(&idleFn, std::memory_order_release);
        }
    }
};
