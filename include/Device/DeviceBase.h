#pragma once
#include <functional>
#include <memory>
#include <QThread>
#include <QTimer>
#include "RUNManager/RunPlan.h"

// ============================================================
// HandleBase — 设备句柄抽象接口
// ============================================================
class HandleBase {
public:
    virtual ~HandleBase() = default;
    virtual bool loop(std::function<void(const QByteArray &)> onData) = 0; // [run 线程] 阻塞
    virtual void breakLoop() = 0;                                           // [主线程] 中断 loop
    virtual bool send(const QByteArray &data) = 0;                          // [主线程] 发送
    virtual QByteArray filter(const QByteArray &raw) = 0;                   // [run 线程] 返回空 = 无效
};

// ============================================================
// DeviceBase — 设备虚基类
//
// 纯虚钩子（子类实现）：无。所有设备行为由 HandleBase + PlanBase 注入。
//
// 线程约定：
//   [主线程]   — 由主线程 / RUNManager 调用
//   [run 线程] — 由 QThread::run() 内部调用
//   [任意线程] — 主线程或 run 线程均可能调用，子类须自行保证线程安全
//
// 注意：不使用 Q_OBJECT，signals 留在派生类中声明。
// ============================================================
class DeviceBase : public QThread {
public:
    explicit DeviceBase(QObject *parent = nullptr) : QThread(parent) {
        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &DeviceBase::onResendTimeout);
    }

    ~DeviceBase() override = default;

    // ════════════════════════════════════════════════════════════
    // 1. 设备连接 / 断联
    // ════════════════════════════════════════════════════════════

    void connectDevice(std::unique_ptr<HandleBase> handle) { // [主线程] 接管句柄所有权
        if (isRunning()) { disconnectFromDevice(); }
        cachedHandle_ = std::move(handle);
        start();
    }

    void disconnectFromDevice() { // [主线程]
        if (!cachedHandle_) { return; }
        cachedHandle_->breakLoop();
        if (wait(2000)) { return; }
        terminate();
        wait();
    }

private:
    // ReSharper disable once CppOverrideWithDifferentVisibility
    void run() override { // [run 线程]
        if (!cachedHandle_) { return; }
        cachedHandle_->loop([this](const QByteArray &data) { onDataReceived(data); });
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
    [[nodiscard]] bool validateToken(const std::shared_ptr<const PlanToken> &token) const {
        return !cachedToken_ || cachedToken_ == token;
    }

    void doRelease() { // [主线程]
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
                               const QByteArray &data) const {
        if (!cachedHandle_) { return false; }
        if (!validateToken(token)) { return false; }
        return cachedHandle_->send(data);
    }

public:
    // ════════════════════════════════════════════════════════════
    // 3. 开始 RunPlan / 停止 RunPlan
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool beginStartRun(std::unique_ptr<PlanBase> plan) { // [主线程]
        if (!isRunning()) { return false; }
        if (!plan || !tryLock(std::shared_ptr(plan->getToken()))) { return false; }
        if (plan->isStop()) { return false; }
        plan->initReceive();
        const bool sendOk = rawSend(cachedToken_, plan->buildCommand());
        cachedPlan_ = std::move(plan);
        resendTimer_.start(cachedPlan_->expectedDurationMs());
        return sendOk;
    }

    [[nodiscard]] bool stopRun(const std::shared_ptr<const PlanToken> &token) { // [主线程]
        if (!validateToken(token)) { return false; }
        doStop();
        return true;
    }

private:
    void doStop() { // [主线程] QTimer 必须在所属线程操作
        resendTimer_.stop();
        cachedPlan_.reset();
    }

protected:
    // ════════════════════════════════════════════════════════════
    // 4. ReceiveHook — 子类覆盖 onReceiveComplete 发射信号
    // ════════════════════════════════════════════════════════════

    virtual void onReceiveComplete() {} // [run 线程] 子类在此 emit 完成信号

private:
    void onDataReceived(const QByteArray &raw) { // 决策节点 [run 线程]
        auto fragment = cachedHandle_->filter(raw);
        if (!cachedPlan_ || fragment.isEmpty()) { return; }
        cachedPlan_->feedData(std::move(fragment));
        if (cachedPlan_->isComplete()) {
            onReceiveComplete();
        }
    }

    // ── 重发 ────────────────────────────────────────────────

    void onResendTimeout() { // [主线程]
        if (!cachedPlan_) { return; }
        rawSend(cachedToken_, cachedPlan_->buildCommand());
        resendTimer_.start(cachedPlan_->expectedDurationMs());
    }

    // ════════════════════════════════════════════════════════════
    // 共享状态
    // ════════════════════════════════════════════════════════════

    std::shared_ptr<const PlanToken> cachedToken_;
    QMetaObject::Connection tokenConnection_;
    std::unique_ptr<PlanBase> cachedPlan_;
    std::unique_ptr<HandleBase> cachedHandle_;
    QTimer resendTimer_;
};
