#pragma once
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

    void testAutoStop();

    void runAutoStop();

private slots:
    void targetArrivedSlot();

public:
    // ── 串口设备连接 ────────────────────────────────────────────
    [[nodiscard]] bool connectToDevice(const QString &portName, const QSerialPort::BaudRate &baudRate,
                                       const QSerialPort::DataBits &dataBits, const QSerialPort::StopBits &stopBits,
                                       const QSerialPort::Parity &parity) const;

    void disconnectFromDevice() const;

    // ── 云台参数配置 ────────────────────────────────────────────
    [[nodiscard]] bool setPresetting(const int &presetting) const;

    [[nodiscard]] bool recallPresetting(const int &presetting) const;

    [[nodiscard]] bool setDeviceSelfCheck() const;

    [[nodiscard]] bool recallDeviceSelfCheck() const;

    [[nodiscard]] bool angleRealTransBack() const;

    [[nodiscard]] bool angleManualTransBack() const;

    [[nodiscard]] bool queryLongitude() const;

    [[nodiscard]] bool queryLatitude() const;

    // ── 角度查询 ────────────────────────────────────────────────
    [[nodiscard]] double getLongitude() const { return serialPort_->getLongitude(); }
    [[nodiscard]] double getLatitude() const { return serialPort_->getLatitude(); }

    // ── 云台测试 ────────────────────────────────────────────────
    [[nodiscard]] bool startTestTRY() const;

    [[nodiscard]] bool startAngleTest(const double &longitude, const double &latitude);

    [[nodiscard]] bool startDirecTest(const PTZSerialPort::Direction &direction, const int &hSpeed, const int &vSpeed);

    [[nodiscard]] bool stopTest();

    // ── 正式运行 ────────────────────────────────────────────────
    [[nodiscard]] bool startRunTRY() const;

    [[nodiscard]] bool startAngleRun(const double &longitude, const double &latitude);

    [[nodiscard]] bool startDirecRun(const PTZSerialPort::Direction &direction, const int &hSpeed, const int &vSpeed);

    [[nodiscard]] bool stopRun();

private:
    void allStop();

    enum class RunType { Stopped, Testing, Running };

    PTZSerialPort *serialPort_;
    const AppStatusBar &appStatus_;
    RunType runType_ = RunType::Stopped;
};
