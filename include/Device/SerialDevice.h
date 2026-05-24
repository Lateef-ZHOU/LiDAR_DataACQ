#pragma once
#include <memory>
#include <QObject>
#include <QTimer>
#include "HandleBase.h"
#include "RUNManager/RunPlan.h"

// ============================================================
// SerialDevice — 串口设备（持有 SerialHandle）
//
// 线程约定：
//   [主线程]   — 公开接口均由主线程 / RUNManager 调用
//   [run 线程] — onDataReceived 由 Handle worker 线程回调
// ============================================================
class SerialDevice : public QObject
{
    Q_OBJECT

public:
    explicit SerialDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent)
        , handle_(statusBar, &SerialDevice::onDataStatic, this)
    {
        connect(&handle_, &SerialHandle::connectionChanged, this, &SerialDevice::doRelease);
        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &SerialDevice::onResendTimeout);
    }

    // ════════════════════════════════════════════════════════════
    // 1. 设备连接 / 断联（幂等）
    // ════════════════════════════════════════════════════════════

    void connectToDevice(const PTZParams &params) { handle_.connectToDevice(params); }  // [主线程]
    void disconnectFromDevice()                 { handle_.disconnectFromDevice(); }      // [主线程]

    // ════════════════════════════════════════════════════════════
    // 2. 鉴权系统
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool tryLock(std::shared_ptr<const PlanToken> token)   // [主线程]
    {
        if (cachedToken_ && cachedToken_ != token) return false;
        cachedToken_ = std::move(token);
        tokenConnection_ = connect(cachedToken_.get(), &QObject::destroyed,
                                   this, &SerialDevice::doRelease);
        return true;
    }

    [[nodiscard]] bool release(const std::shared_ptr<const PlanToken> &token)  // [主线程]
    {
        if (!cachedToken_ || cachedToken_ != token) return false;
        doRelease();
        return true;
    }

    // ════════════════════════════════════════════════════════════
    // 3. rawSend
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool rawSend(const std::shared_ptr<const PlanToken> &token,
                               const QByteArray &data) const               // [主线程]
    {
        if (!validateToken(token)) return false;
        return handle_.send(data);
    }

    // ════════════════════════════════════════════════════════════
    // 4. RunPlan
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool beginStartRun(std::unique_ptr<PlanBase> plan)       // [主线程]
    {
        if (!plan || !tryLock(std::shared_ptr<const PlanToken>(plan->getToken()))) return false;
        if (plan->isStop()) return false;
        plan->initReceive();
        const bool sendOk = rawSend(cachedToken_, plan->buildCommand());
        cachedPlan_ = std::move(plan);
        resendTimer_.start(cachedPlan_->expectedDurationMs());
        return sendOk;
    }

    [[nodiscard]] bool stopRun(const std::shared_ptr<const PlanToken> &token)  // [主线程]
    {
        if (!validateToken(token)) return false;
        doStop();
        return true;
    }

signals:
    void receiveComplete();  // [run 线程] Plan 数据接收完成

private:
    // ── 数据回调（worker 线程） ─────────────────────────────

    static void onDataStatic(void *user, const QByteArray &data)
    {
        static_cast<SerialDevice *>(user)->onDataReceived(data);
    }

    void onDataReceived(const QByteArray &raw)  // [run 线程]
    {
        if (!cachedPlan_) return;
        cachedPlan_->feedData(raw);
        if (cachedPlan_->isComplete()) {
            emit receiveComplete();
        }
    }

    // ── 连接变化 → 销毁令牌 ─────────────────────────────

    void doRelease()  // [主线程]
    {
        if (!cachedToken_) return;
        disconnect(tokenConnection_);
        doStop();
        cachedToken_.reset();
    }

    void doStop()     // [主线程]
    {
        resendTimer_.stop();
        cachedPlan_.reset();
    }

    // ── 重发 ─────────────────────────────────────────────

    void onResendTimeout()  // [主线程]
    {
        if (!cachedPlan_) return;
        rawSend(cachedToken_, cachedPlan_->buildCommand());
        resendTimer_.start(cachedPlan_->expectedDurationMs());
    }

    // ── 辅助 ─────────────────────────────────────────────

    [[nodiscard]] bool validateToken(const std::shared_ptr<const PlanToken> &token) const
    {
        return !cachedToken_ || cachedToken_ == token;
    }

    // ════════════════════════════════════════════════════════════
    // 状态
    // ════════════════════════════════════════════════════════════

    SerialHandle handle_;
    std::shared_ptr<const PlanToken> cachedToken_;
    QMetaObject::Connection tokenConnection_;
    std::unique_ptr<PlanBase> cachedPlan_;
    QTimer resendTimer_;
};
