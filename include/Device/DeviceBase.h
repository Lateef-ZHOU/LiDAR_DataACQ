#pragma once
#include <memory>
#include <QObject>
#include <QTimer>
#include "HandleBase.h"
#include "RUNManager/RunPlan.h"
#include "PTZ/PTZStaticToolkit.h"

// ============================================================
// DeviceBase<HandleT, PlanT> — 设备模板基类（中央集权）
//
// 持有 HandleT handle_，直接调用其接口。
// PlanT 提供编译期类型安全——token 零 cast、鉴权类型化。
//
// 线程约定：
//   [主线程]   — 公开接口均由主线程 / RUNManager 调用
//   [run 线程] — onDataReceived 由 Handle worker 线程回调
// ============================================================
template <typename HandleT, typename PlanT>
class DeviceBase : public QObject
{
public:
    using ParamType = typename HandleT::ParamType;
    using TokenType = typename PlanT::TokenType;

    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar),
          handle_(statusBar, &DeviceBase::onDataStatic, this)
    {
        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &DeviceBase::onResendTimeout);
    }

    // ════════════════════════════════════════════════════════════
    // 1. 设备连接 / 断联（幂等）
    // ════════════════════════════════════════════════════════════

    void connectToDevice(const ParamType &params) { handle_.connectToDevice(params); }
    void disconnectFromDevice() { handle_.disconnectFromDevice(); }

    // ════════════════════════════════════════════════════════════
    // 2. 鉴权系统
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool tryLock(std::shared_ptr<TokenType> token)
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

    [[nodiscard]] bool release(const std::shared_ptr<TokenType> &token)
    {
        if (!validateToken(token))
            return false;
        doRelease();
        return true;
    }

    [[nodiscard]] bool validateToken(const std::shared_ptr<TokenType> &token) const
    {
        if (cachedToken_ && cachedToken_ != token)
        {
            statusBar_.showMessage("令牌无效，设备可能被其他计划占用");
            return false;
        }
        return true;
    }

    // ════════════════════════════════════════════════════════════
    // 3. rawSend
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool rawSend(const std::shared_ptr<TokenType> &token,
                               const QByteArray &data) const
    {
        if (!validateToken(token))
            return false;
        return handle_.send(data);
    }

    // ════════════════════════════════════════════════════════════
    // 4. RunPlan
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool startRun(std::unique_ptr<PlanT> plan)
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
        if (!validateToken(plan->getToken()))
        {
            statusBar_.showMessage("令牌无效，无法启动运行计划");
            return false;
        }
        plan->initReceive();
        const bool sendOk = handle_.send(plan->buildCommand());
        cachedPlan_ = std::move(plan);
        resendTimer_.start(cachedPlan_->expectedDurationMs());
        return sendOk;
    }

    [[nodiscard]] bool stopRun(const std::shared_ptr<TokenType> &token)
    {
        if (!validateToken(token))
            return false;
        doStop();
        return true;
    }

protected:
    const AppStatusBar &statusBar_;
    HandleT handle_;

    // ════════════════════════════════════════════════════════════
    // 数据喂入 Plan（worker 线程）
    // ════════════════════════════════════════════════════════════

    void feedPlan(const QByteArray &raw)
    {
        if (!cachedPlan_)
            return;
        cachedPlan_->feedData(raw);
        if (cachedPlan_->isComplete())
        {
            cachedPlan_.reset();
            QMetaObject::invokeMethod(&resendTimer_, &QTimer::stop, Qt::QueuedConnection);
        }
    }

    // ════════════════════════════════════════════════════════════
    // 钩子函数 — 数据到达通知，子类按需重写（如 PTZ 更新状态栏）
    // ════════════════════════════════════════════════════════════

    virtual void onDataReceived(const QByteArray &raw) {}

private:
    static void onDataStatic(void *user, const QByteArray &data)
    {
        auto *self = static_cast<DeviceBase *>(user);
        self->onDataReceived(data);
        self->feedPlan(data);
    }

    void doRelease()
    {
        if (!cachedToken_)
            return;
        doStop();
        cachedToken_.reset();
    }

    void doStop()
    {
        resendTimer_.stop();
        cachedPlan_.reset();
    }

    void onResendTimeout()
    {
        if (!cachedPlan_)
            return;
        cachedPlan_->initReceive();
        handle_.send(cachedPlan_->buildCommand());
        resendTimer_.start(cachedPlan_->expectedDurationMs());
    }

    std::shared_ptr<TokenType> cachedToken_;
    std::unique_ptr<PlanT> cachedPlan_;
    QTimer resendTimer_;
};

// ============================================================
// SerialDevice — 串口设备
// ============================================================
class SerialDevice : public DeviceBase<SerialHandle, PTZRunPlan>
{
    Q_OBJECT

public:
    using DeviceBase::DeviceBase;

private:
    void onDataReceived(const QByteArray &raw) override
    {
        const auto *angles = reinterpret_cast<const double *>(raw.constData());
        statusBar_.setPTZReceiveStatus(angles[0], angles[1]);
    }
};

// ============================================================
// PcapDevice — 数采设备
// ============================================================
class PcapDevice : public DeviceBase<PcapHandle, DAQRunPlan>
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
};
