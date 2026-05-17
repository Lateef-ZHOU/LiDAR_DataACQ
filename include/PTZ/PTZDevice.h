#pragma once
#include <QThread>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "SignalHandle.h"

// ============================================================
// PTZDevice — 云台设备（串口 I/O + 帧解析 + 角度检测）
//
// 合并原 PTZConnection + PTZPacketReceiver。
// QThread 运行串口事件循环，内部解析 Pelco-D 帧。
// ============================================================
struct RunPlan;
class PTZDevice : public QThread {
    Q_OBJECT public:
    explicit PTZDevice(const AppStatusBar &appStatus, QObject *parent = nullptr);
    ~PTZDevice() override;

    bool connectToDevice(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                         QSerialPort::StopBits stopBits, QSerialPort::Parity parity);
    void disconnectFromDevice();
    [[nodiscard]] bool rawSend(const QByteArray &data);

    bool startRun(std::shared_ptr<RunPlan> plan);
    void stopRun();
    [[nodiscard]] double getLongitude() const { return realLongitude_; }
    [[nodiscard]] double getLatitude() const { return realLatitude_; }

signals:
    void angleRunFinished(std::shared_ptr<RunPlan> plan);
    void connectionError();
    void connectionLost();
    void writeRequested(const QByteArray &byteArray, SignalHandle *handle);

protected:
    void run() override;

private:
    void stop();
    bool openSerialPort(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                        QSerialPort::StopBits stopBits, QSerialPort::Parity parity);
    void closeSerialPort();
    void onFrameReceived(const QByteArray &frame);

    // ── 串口参数 ──────────────────
    QString cachedPortName_;
    QSerialPort::BaudRate cachedBaudRate_{};
    QSerialPort::DataBits cachedDataBits_{};
    QSerialPort::StopBits cachedStopBits_{};
    QSerialPort::Parity cachedParity_{};
    QByteArray buffer_;

    // ── 角度检测 ──────────────────
    std::shared_ptr<RunPlan> cachedPlan_;
    double realLongitude_ = 0.0, realLatitude_ = 0.0;
    double lastLongitude_ = 0.0, lastLatitude_ = 0.0;

    const AppStatusBar &appStatus_;
};
