#pragma once
#include <memory>
#include <optional>
#include <QThread>
#include <QTimer>
#include <type_traits>
#include "RUNManager/RunPlan.h"

// ============================================================
// DeviceBase<PlanT, HandleT, ParamT> — 设备虚基类
//
// 模板参数：
//   PlanT   = PTZRunPlan | DAQRunPlan
//   HandleT — doConnect 返回的设备句柄，缓存于 cachedHandle_，rawSend/doLoop/doDisconnect 共用
//   ParamT  — 连接参数合集，须提供 operator==
//
// 线程约定：
//   [主线程]   — 由主线程 / RUNManager 调用
//   [run 线程] — 由 QThread::run() 内部调用
//   [任意线程] — 主线程或 run 线程均可能调用，子类须自行保证线程安全
//
// 注意：模板类不使用 Q_OBJECT，signals 留在派生类中声明。
// ============================================================
template<typename PlanT, typename HandleT, typename ParamT> class DeviceBase : public QThread {
    static_assert(std::is_pointer_v<HandleT>, "HandleT must be a pointer type, e.g. pcap_t* or QSerialPort*");

public:
    explicit DeviceBase(QObject *parent = nullptr) : QThread(parent) {
        resendTimer_.setSingleShot(true);
        QObject::connect(&resendTimer_, &QTimer::timeout, this, &DeviceBase::onResendTimeout);
    }

    ~DeviceBase() override = default;

    // ════════════════════════════════════════════════════════════
    // 1. 设备连接 / 断联
    // ════════════════════════════════════════════════════════════

    void connectDevice(ParamT params) { // [主线程]
        if (isRunning() && params == cachedParam_) { return; }
        if (isRunning()) { disconnectFromDevice(); }
        cachedParam_ = params;
        start();
    }

    void disconnectFromDevice() { // [主线程]
        breakLoop();
        if (wait(2000)) { return; }
        terminate();
        wait();
    }

private:
    // ── 1. 钩子 ──────────────────────────────────────────────

    virtual HandleT doConnect(const ParamT &params) = 0; // [run 线程]
    virtual void doDisconnect(HandleT handle) = 0; // [run 线程]
    virtual bool doLoop(const HandleT &handle, // [run 线程]
                        void (DeviceBase::*onData)(const QByteArray &)) = 0;

    virtual void breakLoop() = 0; // [主线程]

    // ReSharper disable once CppOverrideWithDifferentVisibility
    void run() override { // [run 线程]
        cachedHandle_ = doConnect(cachedParam_);
        if (!cachedHandle_) { return; }
        doLoop(cachedHandle_, &DeviceBase::onDataReceived);
        doDisconnect(cachedHandle_);
        cachedHandle_ = nullptr;
    }

public:
    // ════════════════════════════════════════════════════════════
    // 2. 鉴权系统
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool tryLock(std::shared_ptr<const PlanToken> token) { // [主线程]
        if (!isRunning()) { return false; }
        if (cachedToken_ && cachedToken_ != token) { return false; }
        cachedToken_ = std::move(token);
        tokenConnection_ = connect(cachedToken_.get(), &QObject::destroyed, this, &DeviceBase::doRelease);
        return true;
    }

    [[nodiscard]] bool release(const std::shared_ptr<const PlanToken> &token) { // [主线程]
        if (!cachedToken_ || cachedToken_ != token) { return false; }
        doRelease();
        return true;
    }

private:
    // ── 2. 内部 ──────────────────────────────────────────────

    [[nodiscard]] bool validateToken(const std::shared_ptr<const PlanToken> &token) const {
        return !cachedToken_ || cachedToken_ == token;
    }

    void doRelease() { // [任意线程] token 析构可能从任意线程触发
        if (!cachedToken_) { return; }
        disconnect(tokenConnection_);
        doStop();
        cachedToken_.reset();
    }

public:
    // ════════════════════════════════════════════════════════════
    // rawSend
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool rawSend(const std::shared_ptr<const PlanToken> &token, // [主线程]
                               const QByteArray &data) {
        if (!cachedHandle_) { return false; }
        if (!validateToken(token)) { return false; }
        return doRawSend(cachedHandle_, data);
    }

private:
    // ── 钩子 ──────────────────────────────────────────────────

    virtual bool doRawSend(HandleT handle, // [主线程]
                           const QByteArray &data) = 0; // PTZ 内部用 invokeMethod 投递到 run 线程

public:
    // ════════════════════════════════════════════════════════════
    // 3. 开始 RunPlan / 停止 RunPlan
    // ════════════════════════════════════════════════════════════

    // 鉴权 + 发送 + 启动重发定时器。plan 被移走（cachedPlan_），调用方后续不可再访问。
    // Stop 模式：doStop 已调用，plan 未被消耗，返回 false，调用方应 emit runFinished。
    // 失败：返回 false。
    [[nodiscard]] bool beginStartRun(PlanT &plan) { // [主线程]
        if (!isRunning()) { return false; }
        if (!tryLock(std::shared_ptr(plan.token))) { return false; }
        if (plan.mode == PlanT::Mode::Stop) {
            doStop();
            return false;
        }
        cachedPlan_.emplace(std::move(plan));
        rawSend(cachedToken_, cachedPlan_->buildCommand());
        resendTimer_.start(cachedPlan_->expectedDurationMs());
        return true;
    }

    [[nodiscard]] bool stopRun(const std::shared_ptr<const PlanToken> &token) { // [主线程]
        if (!cachedToken_ || cachedToken_ != token) { return false; }
        doStop();
        return true;
    }

private:
    // ── 3. 钩子 + 内部 ───────────────────────────────────────

    virtual void doStopImpl() = 0; // [任意线程]

    void doStop() { // [任意线程]
        resendTimer_.stop();
        doStopImpl();
        cachedPlan_.reset();
    }

    // ════════════════════════════════════════════════════════════
    // 4. ReceiveHook
    // ════════════════════════════════════════════════════════════

    virtual void doReceiveData(const QByteArray &data) = 0; // [run 线程] 常态化
    virtual void doReceiveDataWithPlan(const QByteArray &data, // [run 线程] 条件化
                                       PlanT &plan) = 0;

    void onDataReceived(const QByteArray &data) { // 决策节点
        doReceiveData(data);
        if (!cachedPlan_) { return; }
        doReceiveDataWithPlan(data, *cachedPlan_);
    }

    // ── 4. 重发 ──────────────────────────────────────────────

    void onResendTimeout() {
        if (!cachedPlan_) { return; }
        rawSend(cachedToken_, cachedPlan_->buildCommand());
        resendTimer_.start(cachedPlan_->expectedDurationMs());
    }

    // ════════════════════════════════════════════════════════════
    // 共享状态
    // ════════════════════════════════════════════════════════════

    std::shared_ptr<const PlanToken> cachedToken_;
    QMetaObject::Connection tokenConnection_;
    std::optional<PlanT> cachedPlan_;
    HandleT cachedHandle_{}; // [run 线程] 写入 / [主线程] rawSend 只读
    ParamT cachedParam_{}; // [主线程]
    QTimer resendTimer_; // [主线程] RunPlan 重发定时器
};
