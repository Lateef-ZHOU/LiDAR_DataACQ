#pragma once

#include <QSerialPort>
#include <QThread>
#include "AppStatusBar.h"
#include "SignalHandle.h"

// ============================================================
// PTZConnection — 串口裸 I/O（QThread 事件循环）
//
// 职责：串口打开/关闭、原始字节写入、readyRead 转发。
// 不涉及 PTZ 协议解析。
// ============================================================
class PTZConnection : public QThread {
    Q_OBJECT public:
    explicit PTZConnection(const AppStatusBar &appStatus, QObject *parent = nullptr);

    ~PTZConnection() override;

    bool connectToDevice(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                         QSerialPort::StopBits stopBits, QSerialPort::Parity parity);

    void disconnectFromDevice();

    bool rawSend(const QByteArray &data);

signals:
    void frameReceived(const QByteArray &frame);
    void connectionError();
    void connectionLost();

    // 内部信号：跨线程写入
    void writeRequested(const QByteArray &byteArray, SignalHandle *handle);

protected:
    void run() override;

private:
    void stop();

    bool openSerialPort(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                        QSerialPort::StopBits stopBits, QSerialPort::Parity parity);

    void closeSerialPort();

    QString cachedPortName_{};
    QSerialPort::BaudRate cachedBaudRate_{};
    QSerialPort::DataBits cachedDataBits_{};
    QSerialPort::StopBits cachedStopBits_{};
    QSerialPort::Parity cachedParity_{};
    QByteArray buffer_;
    const AppStatusBar &appStatus_;
};
