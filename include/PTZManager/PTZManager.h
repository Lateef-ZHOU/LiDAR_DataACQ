#pragma once
#include <QObject>
#include "AppStatusBar.h"
#include "PTZSerialPort.h"

// ============================================================
// PTZManager — PTZ 云台控制管理器
//
// V7 变化：
//   · 非单例，构造时接收 const AppStatusBar& 引用
//   · 移除 PTZAggregation（参数由调用方传入）
//   · 拥有 PTZSerialPort 子对象
//   · 角度参数统一为 double（度）
//
// 生命周期：由 AppWindow 以值方式持有。
// ============================================================
class PTZManager : public QObject {
    Q_OBJECT public:
    explicit PTZManager(const AppStatusBar &appStatus, QObject *parent = nullptr);

    ~PTZManager() override;

signals:
    void testTargetArrived();

    void runTargetArrived();

    void runAutoExit();

private slots:
    void targetArrivedSlot();

public:
    // ── 串口设备连接 ────────────────────────────────────────────
    bool connectToDevice(const QString &portName, const QSerialPort::BaudRate &baudRate,
                         const QSerialPort::DataBits &dataBits, const QSerialPort::StopBits &stopBits,
                         const QSerialPort::Parity &parity) const;

    void disconnectFromDevice();

    // ── 云台参数配置 ────────────────────────────────────────────
    bool setPresetting(const int &presetting) const;

    bool recallPresetting(const int &presetting) const;

    bool setDeviceSelfCheck() const;

    bool recallDeviceSelfCheck() const;

    bool angleRealTransBack() const;

    bool angleManualTransBack() const;

    bool queryLongitude() const;

    bool queryLatitude() const;

    // ── 云台测试 ────────────────────────────────────────────────
    bool startTestTRY() const;

    bool startAngleTest(const double &longitude, const double &latitude);

    bool startDirecTest(const PTZSerialPort::Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed);

    bool stopTest();

    // ── 正式运行 ────────────────────────────────────────────────
    bool startRunTRY() const;

    bool startAngleRun(const double &longitude, const double &latitude);

    bool startDirecRun(const PTZSerialPort::Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed);

    bool stopRun();

private:
    enum class RunType { Stopped, Testing, Running };

    PTZSerialPort *serialPort_;
    const AppStatusBar &appStatus_;
    RunType runType_ = RunType::Stopped;
};
