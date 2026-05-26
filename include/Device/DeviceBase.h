#pragma once
#include <memory>
#include <QObject>
#include <QTimer>
#include "HandleBase.h"
#include "RUNManager/RunPlan.h"
#include "PTZ/PTZStaticToolkit.h"

// ============================================================
// DeviceBaseSignal — 非模板信号基类
//
// Qt MOC 不支持模板 QObject，因此将信号提取到非模板基类。
// DeviceBase<HandleT> 继承此类，可在 feedPlan 中直接 emit。
// ============================================================
class DeviceBaseSignal : public QObject
{
    Q_OBJECT

public:
    explicit DeviceBaseSignal(QObject *parent = nullptr) : QObject(parent) {}

signals:
    void receiveComplete(std::shared_ptr<const TokenBase> token);
};

// ============================================================
// DeviceBase<HandleT> — 设备模板基类（中央集权）
//
// 持有 HandleT handle_，直接调用其接口：
//   handle_.isOpen() / handle_.send() / handle_.disconnectFromDevice()
//   handle_.connectToDevice(params) — ParamType 自动推导
//
// 不再通过 pure virtual 转发——派生类只需实现唯一虚函数
// onDataReceived 来表达数据解析行为差异。
//
// 线程约定：
//   [主线程]   — 公开接口均由主线程 / RUNManager 调用
//   [run 线程] — onDataReceived 由 Handle worker 线程回调
// ============================================================
template <typename HandleT>
class DeviceBase : public DeviceBaseSignal
{
public:
    using ParamType = typename HandleT::ParamType;

    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBaseSignal(parent), statusBar_(statusBar),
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

    [[nodiscard]] bool tryLock(std::shared_ptr<const TokenBase> token)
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

    [[nodiscard]] bool release(const std::shared_ptr<const TokenBase> &token)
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
                               const QByteArray &data) const
    {
        if (!validateToken(token))
            return false;
        return handle_.send(data);
    }

    // ════════════════════════════════════════════════════════════
    // 4. RunPlan
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] bool startRun(std::unique_ptr<PlanBase> plan)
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
        const bool sendOk = handle_.send(plan->buildCommand());
        cachedPlan_ = std::move(plan);
        resendTimer_.start(cachedPlan_->expectedDurationMs());
        return sendOk;
    }

    [[nodiscard]] bool stopRun(const std::shared_ptr<const TokenBase> &token)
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
            cachedPlan_->emitResult();
            emit DeviceBaseSignal::receiveComplete(cachedPlan_->getToken());
            cachedPlan_.reset();
            QMetaObject::invokeMethod(&resendTimer_, &QTimer::stop, Qt::QueuedConnection);
        }
    }

    // ════════════════════════════════════════════════════════════
    // 唯一虚函数 — 各设备数据解析的行为差异在此
    // ════════════════════════════════════════════════════════════

    virtual void onDataReceived(const QByteArray &raw) = 0;

private:
    static void onDataStatic(void *user, const QByteArray &data)
    {
        static_cast<DeviceBase *>(user)->onDataReceived(data);
    }

    [[nodiscard]] bool validateToken(const std::shared_ptr<const TokenBase> &token) const
    {
        if (cachedToken_ && cachedToken_ != token)
        {
            statusBar_.showMessage("令牌无效，设备可能被其他计划占用");
            return false;
        }
        return true;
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
    using DeviceBase::DeviceBase;

private:
    void onDataReceived(const QByteArray &raw) override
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

private:
    void onDataReceived(const QByteArray &raw) override
    {
        feedPlan(raw);
    }
};
