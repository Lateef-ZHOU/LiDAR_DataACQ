#pragma once
#include <optional>
#include <QThread>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "SignalHandle.h"
#include "RUNManager/RunPlan.h"

class PTZDevice : public QThread {
    Q_OBJECT
public:
    explicit PTZDevice(const AppStatusBar &appStatus, QObject *parent = nullptr);
    ~PTZDevice() override;

    bool connectToDevice(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                         QSerialPort::StopBits stopBits, QSerialPort::Parity parity);
    void disconnectFromDevice();

    [[nodiscard]] bool rawSend(const QByteArray &data);
    [[nodiscard]] bool tryLock(std::shared_ptr<const PlanToken> token);
    void release(std::shared_ptr<const PlanToken> token);
    bool startRun(PTZRunPlan plan);
    void stopRun(const std::shared_ptr<const PlanToken> &token);

    [[nodiscard]] double getLongitude() const { return realLongitude_; }
    [[nodiscard]] double getLatitude() const { return realLatitude_; }

signals:
    void runFinished(PTZRunPlan plan);
    void angleReached(PTZResult result);
    void connectionError();
    void writeRequested(const QByteArray &byteArray, SignalHandle *handle);

protected:
    void run() override;

private:
    void stop();
    bool openSerialPort(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                        QSerialPort::StopBits stopBits, QSerialPort::Parity parity);
    void closeSerialPort();
    void onFrameReceived(const QByteArray &frame);

    void doStopRun();
    void doRelease();

    QString cachedPortName_;
    QSerialPort::BaudRate cachedBaudRate_{};
    QSerialPort::DataBits cachedDataBits_{};
    QSerialPort::StopBits cachedStopBits_{};
    QSerialPort::Parity cachedParity_{};
    QByteArray buffer_;

    std::shared_ptr<const PlanToken> cachedToken_;
    QMetaObject::Connection tokenConnection_;
    std::optional<PTZRunPlan> cachedPlan_;
    double realLongitude_ = 0.0, realLatitude_ = 0.0;
    double lastLongitude_ = 0.0, lastLatitude_ = 0.0;

    const AppStatusBar &appStatus_;
};
