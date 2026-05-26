#pragma once
#include <memory>
#include <QObject>
#include <QTimer>
#include "HandleBase.h"
#include "RUNManager/RunPlan.h"
#include "PTZ/PTZStaticToolkit.h"

// ============================================================
// DeviceBase<HandleT> — 设备模板基类
//
// 公共逻辑：鉴权、RunPlan、重发定时器。回调由派生类以静态
// 函数提供，构造时注入，避免虚函数查表。
//
// 线程约定：
//   [主线程]   — 公开接口均由主线程 / RUNManager 调用
//   [run 线程] — onDataReceived 由 Handle worker 线程回调
// ============================================================
template <typename HandleT>
class DeviceBase : public QObject
{
    using ParamT = typename HandleT::ParamType;

public:
    DeviceBase(const AppStatusBar &statusBar, DataCallback onData, void *onDataUser,
               QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar), handle_(statusBar, onData, onDataUser)
    {
        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &DeviceBase::onResendTimeout);
    }

    // ════════════════════════════════════════════════════════════
    // 1. 设备连接 / 断联（幂等）
    // ════════════════════════════════════════════════════════════

    void connectToDevice(const ParamT &params) { handle_.connectToDevice(params); } // [主线程]
    void disconnectFromDevice() { handle_.disconnectFromDevice(); }                 // [主线程]

    // ════════════════════════════════════════════════════════════
    // 2. 鉴权系统
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool tryLock(std::shared_ptr<const TokenBase> token) // [主线程]
    {
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法锁定句柄");
            return false;
        }
        if (!validateToken(token))
            return false;
        cachedToken_ = std::move(token);
        return true;
    }

    [[nodiscard]] bool release(const std::shared_ptr<const TokenBase> &token) // [主线程]
    {
        if (!validateToken(token))
            return false;
        doRelease();
        return true;
    }

    // ════════════════════════════════════════════════════════════
    // 3. rawSend
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool rawSend(const std::shared_ptr<const TokenBase> &token,
                               const QByteArray &data) const // [主线程]
    {
        if (!validateToken(token))
            return false;
        return handle_.send(data);
    }

    // ════════════════════════════════════════════════════════════
    // 4. RunPlan
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool startRun(std::unique_ptr<PlanBase> plan) // [主线程]
    {
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法启动运行计划");
            return false;
        }
        if (!plan)
        {
            statusBar_.showMessage("运行计划为空，无法启动");
            return false;
        }
        if (!validateToken(std::shared_ptr<const TokenBase>(plan->getToken())))
        {
            statusBar_.showMessage("令牌无效，无法启动运行计划");
            return false;
        }
        plan->initReceive();
        const bool sendOk = rawSend(cachedToken_, plan->buildCommand());
        cachedPlan_ = std::move(plan);
        resendTimer_.start(cachedPlan_->expectedDurationMs());
        return sendOk;
    }

    [[nodiscard]] bool stopRun(const std::shared_ptr<const TokenBase> &token) // [主线程]
    {
        if (!validateToken(token))
            return false;
        doStop();
        return true;
    }

protected:
    const AppStatusBar &statusBar_;

    // ════════════════════════════════════════════════════════════
    // 数据喂入 Plan（worker 线程） — 由派生类 onDataReceived 调用
    // ════════════════════════════════════════════════════════════

    void feedPlan(const QByteArray &raw) // [run 线程]
    {
        if (!cachedPlan_)
            return;
        cachedPlan_->feedData(raw);
        if (cachedPlan_->isComplete())
        {
            cachedPlan_->emitResult();
            onReceiveComplete(std::move(cachedPlan_));
            QMetaObject::invokeMethod(resendTimer_, &QTimer::stop, Qt::QueuedConnection);
        }
    }

    virtual void onReceiveComplete(std::unique_ptr<PlanBase> plan) = 0;

private:
    // ── 连接变化 → 销毁令牌（链式触发 doRelease） ──────

    void doRelease() // [主线程]
    {
        if (!cachedToken_)
            return;
        doStop();
        cachedToken_.reset();
    }

    void doStop() // [主线程]
    {
        resendTimer_.stop();
        cachedPlan_.reset();
    }

    // ── 重发 ─────────────────────────────────────────────

    bool onResendTimeout() // [主线程]
    {
        if (!cachedPlan_)
            return;
        cachedPlan_->initReceive();
        const bool sendOk = handle_.send(cachedPlan_->buildCommand());
        resendTimer_.start(cachedPlan_->expectedDurationMs());
        return sendOk;
    }

    // ── 辅助 ─────────────────────────────────────────────

    [[nodiscard]] bool validateToken(const std::shared_ptr<const TokenBase> &token) const
    {
        if (cachedToken_ && cachedToken_ != token)
        {
            statusBar_.showMessage("令牌无效，设备可能被其他计划占用");
            return false;
        }
        return true;
    }

    // ════════════════════════════════════════════════════════════
    // 状态
    // ════════════════════════════════════════════════════════════

    HandleT handle_;
    std::shared_ptr<const TokenBase> cachedToken_;
    std::unique_ptr<PlanBase> cachedPlan_;
    QTimer resendTimer_;
};

// ============================================================
// SerialDevice — 串口设备
// ============================================================
class SerialDevice : public DeviceBase<SerialHandle>
{
    Q_OBJECT

public:
    explicit SerialDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, &SerialDevice::onDataStatic, this, parent) {}

signals:
    void receiveComplete(std::shared_ptr<const TokenBase> token);

protected:
    void onReceiveComplete(std::unique_ptr<PlanBase> plan) override { emit receiveComplete(plan->getToken()); }

private:
    static void onDataStatic(void *user, const QByteArray &data)
    {
        static_cast<SerialDevice *>(user)->onDataReceived(data);
    }

    // angle_[0]=realLon angle_[1]=realLat angle_[2]=lastLon angle_[3]=lastLat
    void onDataReceived(const QByteArray &raw) // [run 线程]
    {
        const auto type = static_cast<quint8>(raw[3]);
        switch (type)
        {
        case 0x59:
            angle_[2] = angle_[0];
            angle_[0] = PTZStaticToolkit::Code2Longitude(
                qFromBigEndian<quint16>(raw.constData() + 4));
            break;
        case 0x5b:
            angle_[3] = angle_[1];
            angle_[1] = PTZStaticToolkit::Code2Latitude(
                qFromBigEndian<quint16>(raw.constData() + 4));
            break;
        default:
            return;
        }
        statusBar_.setPTZReceiveStatus(angle_[0], angle_[1]);
        feedPlan(QByteArray::fromRawData(reinterpret_cast<const char *>(angle_), sizeof(angle_)));
    }

    double angle_[4] = {};
};

// ============================================================
// PcapDevice — 数采设备
// ============================================================
class PcapDevice : public DeviceBase<PcapHandle>
{
    Q_OBJECT

public:
    explicit PcapDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, &PcapDevice::onDataStatic, this, parent) {}

signals:
    void receiveComplete(std::shared_ptr<const TokenBase> token);

protected:
    void onReceiveComplete(std::unique_ptr<PlanBase> plan) override { emit receiveComplete(plan->getToken()); }

private:
    static void onDataStatic(void *user, const QByteArray &data)
    {
        static_cast<PcapDevice *>(user)->onDataReceived(data);
    }

    void onDataReceived(const QByteArray &raw) // [run 线程]
    {
        feedPlan(raw);
    }
};
