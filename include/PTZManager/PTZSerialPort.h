#pragma once
#include <QSerialPort>
#include <QThread>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "PTZStaticToolkit.h"

// ============================================================
// PTZSerialPort — PTZ 串口通信线程
//
// V7 变化：
//   · 非单例，构造时接收 const AppStatusBar& 引用
//   · ConnectToDevice() 接收全部串口参数（不再拉取单例）
//   · SendGoToWards() 接收速度参数（不再拉取 PTZAggregation）
//   · 角度信号改用 double（度），协议内部仍用 quint16（0.01°）
//   · 状态消息通过 appStatus_ 引用发送
// ============================================================
class PTZSerialPort : public QThread {
    Q_OBJECT public:
    explicit PTZSerialPort(const AppStatusBar &appStatus, QObject *parent = nullptr);

    ~PTZSerialPort() override;

    // 设备连接服务
signals:
    void runAutoExit();

public:
    bool connectToDevice(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                         QSerialPort::StopBits stopBits, QSerialPort::Parity parity);

    void disconnectFromDevice();

protected:
    void run() override;

    void stop();
private:
    bool openSerialPort(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                         QSerialPort::StopBits stopBits, QSerialPort::Parity parity);
    void closeSerialPort();

private:
    // ── 缓存串口参数（用于检测参数变更）─────────────────────────
    QString cachedPortName_;
    QSerialPort::BaudRate cachedBaudRate_ = QSerialPort::Baud9600;
    QSerialPort::DataBits cachedDataBits_ = QSerialPort::Data8;
    QSerialPort::StopBits cachedStopBits_ = QSerialPort::OneStop;
    QSerialPort::Parity cachedParity_ = QSerialPort::NoParity;

    // 参数配置服务
signals:
    void writeData(const QByteArray &byteArray);

public:
    enum class Direction { Up, RightUp, Right, RightDown, Down, LeftDown, Left, LeftUp };

    bool sendPresetting(const quint8 &presetting, const bool &settingFlag) const;

    bool startAngleRunTRY() const;

    bool startAngleRun(const double &longitude, const double &latitude);

    bool startDirecRunTRY() const;

    bool startDirecRun(const Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed);

    bool queryLongitude() const;

    bool queryLatitude() const;

    bool stopRun() const;


signals:
    // 数据接受服务
    void targetArrived(const double &longitude, const double &latitude);

private:
    void readDataSlot(QSerialPort &serialPort);

    // ── 接收缓冲区（7 字节帧）───────────────────────────────────
    quint8 readBuffer_[7] = {};
    bool bufferFilledFlag_ = false;

    // ── 目标角度到达检测 ────────────────────────────────────────
    std::atomic_bool targetCheckFlag_ = false;
    std::atomic<quint16> targetLongitude_ = 0;
    std::atomic<quint16> targetLatitude_ = 0;
    quint16 realLongitude_ = 0;
    quint16 realLatitude_ = 0;
    quint16 lastLongitude_ = 0;
    quint16 lastLatitude_ = 0;

    // ── 状态栏引用 ──────────────────────────────────────────────
    const AppStatusBar &appStatus_;
};
