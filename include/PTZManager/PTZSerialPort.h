#pragma once
#include <atomic>
#include <QString>
#include <QThread>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "SignalHandle.h"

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
    void connectionLost();

public:
    bool connectToDevice(const QString &portName, const QSerialPort::BaudRate &baudRate,
                         const QSerialPort::DataBits &dataBits, const QSerialPort::StopBits &stopBits,
                         const QSerialPort::Parity &parity);

    void disconnectFromDevice();

protected:
    void run() override;

    void stop();

private:
    bool openSerialPort(const QString &portName, const QSerialPort::BaudRate &baudRate,
                        const QSerialPort::DataBits &dataBits, const QSerialPort::StopBits &stopBits,
                        const QSerialPort::Parity &parity);

    void closeSerialPort();

private:
    // ── 缓存串口参数（用于检测参数变更）─────────────────────────
    QString cachedPortName_;
    QSerialPort::BaudRate cachedBaudRate_ = QSerialPort::Baud9600;
    QSerialPort::DataBits cachedDataBits_ = QSerialPort::Data8;
    QSerialPort::StopBits cachedStopBits_ = QSerialPort::OneStop;
    QSerialPort::Parity cachedParity_ = QSerialPort::NoParity;

    // ── 线程启动握手（用于 openSerialPort 获取 run() 的端口打开结果）
    // SignalHandle startupHandle_;

    // 参数配置服务
signals:
    void writeDataSignal(const QByteArray &byteArray, SignalHandle *handle);

public:
    enum class Direction { Up, RightUp, Right, RightDown, Down, LeftDown, Left, LeftUp };

    [[nodiscard]] static QString directionName(const Direction &dir);

    [[nodiscard]] double getLongitude() const { return isRunning() ? realLongitude_ : 0.0; }
    [[nodiscard]] double getLatitude() const { return isRunning() ? realLatitude_ : 0.0; }

    [[nodiscard]] bool sendPresetting(const quint8 &presetting, const bool &settingFlag);

    [[nodiscard]] bool startRunTRY() const;

    [[nodiscard]] bool startAngleRun(const double &longitude, const double &latitude);

    [[nodiscard]] bool startDirecRun(const Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed);

    [[nodiscard]] bool queryLongitude();

    [[nodiscard]] bool queryLatitude();

    void stopRun();


signals:
    // 数据接受服务
    void angleRunFinished(const double &longitude, const double &latitude);

    void direcRunFinished(const Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed);

private:
    void readDataSlot(QSerialPort &serialPort);

    [[nodiscard]] static QMap<Direction, QString> buildDirecMap();

    // ── 接收缓冲区（7 字节帧）───────────────────────────────────
    quint8 readBuffer_[7] = {};
    bool bufferFilledFlag_ = false;

    // ── 运行状态（用于 readDataSlot 目标检测逻辑）──────────────
    enum class RunState { Stop, AngleRunning, DirecRunning };
    std::atomic<RunState> runState_ = RunState::Stop;
    double targetLongitude_ = 0.0;
    double targetLatitude_ = 0.0;
    double realLongitude_ = 0.0;
    double realLatitude_ = 0.0;
    double lastLongitude_ = 0.0;
    double lastLatitude_ = 0.0;

    // ── 状态栏引用 ──────────────────────────────────────────────
    const AppStatusBar &appStatus_;
};

Q_DECLARE_METATYPE(SignalHandle *)
