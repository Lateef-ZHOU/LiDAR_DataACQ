#include "PTZSerialPort.h"
#include <numeric>
#include <QtEndian>
#include "AppConfig.h"
#include "PTZStaticToolkit.h"

// ============================================================
// 构造 / 析构
// ============================================================
PTZSerialPort::PTZSerialPort(const AppStatusBar &appStatus, QObject *parent) : QThread(parent),
                                                                               appStatus_(appStatus) {
    connect(this, &PTZSerialPort::connectionLost, this, &PTZSerialPort::disconnectFromDevice);
}

PTZSerialPort::~PTZSerialPort() { disconnectFromDevice(); }

// ReSharper disable once CppDFAConstantFunctionResult
bool PTZSerialPort::connectToDevice(const QString &portName, const QSerialPort::BaudRate &baudRate,
                                    const QSerialPort::DataBits &dataBits, const QSerialPort::StopBits &stopBits,
                                    const QSerialPort::Parity &parity) {
    // ReSharper disable once CppDFAConstantConditions
    // ReSharper disable once CppDFAUnreachableCode
    if (!openSerialPort(portName, baudRate, dataBits, stopBits, parity)) { return false; }

    appStatus_.setPTZSerialStatus(portName);
    return true;
}

void PTZSerialPort::disconnectFromDevice() {
    closeSerialPort();
    appStatus_.resetPTZSerialStatus();
}

// ============================================================
// QThread::run — 串口事件循环
// ============================================================
void PTZSerialPort::run() {
    QSerialPort serialPort(cachedPortName_);
    serialPort.setBaudRate(cachedBaudRate_);
    serialPort.setDataBits(cachedDataBits_);
    serialPort.setStopBits(cachedStopBits_);
    serialPort.setParity(cachedParity_);

    if (!serialPort.open(QSerialPort::OpenModeFlag::ReadWrite)) {
        appStatus_.showMessage("串口设备连接失败");
        emit connectionLost();
        // startupHandle_.setResult(false);
        return;
    }

    // 端口打开成功 — 通知调用方，然后进入事件循环
    // startupHandle_.setResult(true);

    const QMetaObject::Connection readConnection = connect(&serialPort, &QSerialPort::readyRead, &serialPort,
                                                           [this, &serialPort] { readDataSlot(serialPort); },
                                                           Qt::DirectConnection);

    const QMetaObject::Connection writeConnection = connect(this, &PTZSerialPort::writeDataSignal, &serialPort,
                                                            [&serialPort](const QByteArray &byteArray,
                                                                          SignalHandle *handle) {
                                                                if (!handle) return;
                                                                handle->setResult(
                                                                    serialPort.write(byteArray) != -1 && serialPort.
                                                                    flush());
                                                            }, Qt::QueuedConnection);

    exec();
    stopRun();
    disconnect(readConnection);
    disconnect(writeConnection);
    serialPort.close();
    emit connectionLost();
}

void PTZSerialPort::stop() {
    if (!isRunning()) { return; }
    quit();
    wait();
}

bool PTZSerialPort::openSerialPort(const QString &portName, const QSerialPort::BaudRate &baudRate,
                                   const QSerialPort::DataBits &dataBits, const QSerialPort::StopBits &stopBits,
                                   const QSerialPort::Parity &parity) {
    // 参数变更时先断开旧连接
    if (isRunning() && (cachedPortName_ != portName || cachedBaudRate_ != baudRate || cachedDataBits_ != dataBits ||
                        cachedStopBits_ != stopBits || cachedParity_ != parity)) { closeSerialPort(); }

    if (!isRunning()) {
        cachedPortName_ = portName;
        cachedBaudRate_ = baudRate;
        cachedDataBits_ = dataBits;
        cachedStopBits_ = stopBits;
        cachedParity_ = parity;

        // startupHandle_.reset();
        start();
        // if (!startupHandle_.waitForResult()) return false;
    }
    return true;
}

void PTZSerialPort::closeSerialPort() { stop(); }


// ============================================================
// 指令下发
// ============================================================
bool PTZSerialPort::sendPresetting(const quint8 &presetting, const bool &settingFlag) {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能设置预置位");
        return false;
    }
    quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x00, 0x00};
    byteArray[3] = settingFlag ? 0x03 : 0x07;
    byteArray[5] = presetting;
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    SignalHandle handle;
    emit writeDataSignal(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)), &handle);
    if (!handle.waitForResult()) {
        appStatus_.showMessage("串口写入失败");
        return false;
    }
    return true;
}

bool PTZSerialPort::startRunTRY() const {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能控制运行");
        return false;
    }
    return true;
}

bool PTZSerialPort::startAngleRun(const double &longitude, const double &latitude) {
    if (!startRunTRY()) { return false; }
    targetLongitude_ = longitude;
    targetLatitude_ = latitude;

    // 发送水平角度
    quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x4b};
    const quint16 longitudeCode = PTZStaticToolkit::Longitude2Code(longitude);
    byteArray[4] = static_cast<quint8>(longitudeCode >> 8 & 0xff);
    byteArray[5] = static_cast<quint8>(longitudeCode & 0xff);
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    SignalHandle hHandle;
    emit writeDataSignal(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)), &hHandle);

    // 发送垂直角度
    byteArray[3] = 0x4d;
    const quint16 latitudeCode = PTZStaticToolkit::Latitude2Code(latitude);
    byteArray[4] = static_cast<quint8>(latitudeCode >> 8 & 0xff);
    byteArray[5] = static_cast<quint8>(latitudeCode & 0xff);
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    SignalHandle vHandle;
    emit writeDataSignal(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)), &vHandle);

    if (!hHandle.waitForResult() || !vHandle.waitForResult()) {
        appStatus_.showMessage("串口写入失败");
        return false;
    }
    runState_.store(RunState::AngleRunning, std::memory_order_release);
    return true;
}

bool PTZSerialPort::startDirecRun(const Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed) {
    if (!startRunTRY()) { return false; }
    quint8 byteArray[7] = {0xff, 0x01, 0x00};
    byteArray[4] = hSpeed;
    byteArray[5] = vSpeed;

    switch (direction) {
        case Direction::Up: byteArray[3] = 0x08;
            break;
        case Direction::RightUp: byteArray[3] = 0x0a;
            break;
        case Direction::Right: byteArray[3] = 0x02;
            break;
        case Direction::RightDown: byteArray[3] = 0x12;
            break;
        case Direction::Down: byteArray[3] = 0x10;
            break;
        case Direction::LeftDown: byteArray[3] = 0x14;
            break;
        case Direction::Left: byteArray[3] = 0x04;
            break;
        case Direction::LeftUp: byteArray[3] = 0x0c;
            break;
    }
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    SignalHandle handle;
    emit writeDataSignal(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)), &handle);
    if (!handle.waitForResult()) {
        appStatus_.showMessage("串口写入失败");
        return false;
    }
    runState_.store(RunState::DirecRunning, std::memory_order_release);
    return true;
}

bool PTZSerialPort::queryLongitude() {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能查询角度");
        return false;
    }
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x51, 0x00, 0x00, 0x52};
    SignalHandle handle;
    emit writeDataSignal(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)), &handle);
    if (!handle.waitForResult()) {
        appStatus_.showMessage("串口写入失败");
        return false;
    }
    return true;
}

bool PTZSerialPort::queryLatitude() {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能查询角度");
        return false;
    }
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x53, 0x00, 0x00, 0x54};
    SignalHandle handle;
    emit writeDataSignal(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)), &handle);
    if (!handle.waitForResult()) {
        appStatus_.showMessage("串口写入失败");
        return false;
    }
    return true;
}

void PTZSerialPort::stopRun() {
    if (!isRunning()) { return; }
    runState_.store(RunState::Stop, std::memory_order_release);
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x01};
    SignalHandle handle;
    emit writeDataSignal(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)), &handle);
    if (!handle.waitForResult()) appStatus_.showMessage("串口写入失败");
}

// ============================================================
// readDataSlot — 帧解析（在串口线程内由 readyRead 触发）
// ============================================================
void PTZSerialPort::readDataSlot(QSerialPort &serialPort) {
    while (serialPort.bytesAvailable() > 0) {
        if (bufferFilledFlag_ && serialPort.read(reinterpret_cast<char *>(&readBuffer_[6]), 1) == 1) {
            // Buffer 满，续读 1 字节 → 进入帧判断
        } else if (!bufferFilledFlag_ && serialPort.bytesAvailable() >= 7 && serialPort.
                   read(reinterpret_cast<char *>(readBuffer_), 7) == 7) { bufferFilledFlag_ = true; } else { return; }

        // 帧头 + 校验和检查
        if (readBuffer_[0] != 0xff || (std::accumulate(readBuffer_ + 1, readBuffer_ + 6, 0u) & 0xff) != readBuffer_[
                6]) {
            std::memmove(readBuffer_, readBuffer_ + 1, 6);
            continue;
        }

        // 完整帧 — 解析
        bufferFilledFlag_ = false;
        switch (readBuffer_[3]) {
            case 0x59: {
                lastLongitude_ = realLongitude_;
                realLongitude_ = PTZStaticToolkit::Code2Longitude(qFromBigEndian<quint16>(readBuffer_ + 4));
                break;
            }
            case 0x5b: {
                lastLatitude_ = realLatitude_;
                realLatitude_ = PTZStaticToolkit::Code2Latitude(qFromBigEndian<quint16>(readBuffer_ + 4));
                break;
            }
            default: return;
        }

        appStatus_.setPTZReceiveStatus(realLongitude_, realLatitude_);
        if (runState_.load(std::memory_order_acquire) != RunState::AngleRunning) { return; }
        static constexpr double kRobustAngle = AppConfig::PTZMotor::robustAngle;
        const bool isStatic = realLongitude_ == lastLongitude_ && realLatitude_ == lastLatitude_;
        const bool isLongitudeArrived = realLongitude_ < targetLongitude_ + kRobustAngle && realLongitude_ >
                                        targetLongitude_ - kRobustAngle;
        const bool isLatitudeArrived = realLatitude_ < targetLatitude_ + kRobustAngle && realLatitude_ > targetLatitude_
                                       - kRobustAngle;
        if (!isStatic || !isLongitudeArrived || !isLatitudeArrived) { return; }
        runState_.store(RunState::Stop, std::memory_order_release);
        emit angleRunFinished(realLongitude_, realLatitude_);
        appStatus_.showMessage(QString("到达水平：%1° 垂直：%2°").arg(realLongitude_, 0, 'f', 2).arg(realLatitude_, 0, 'f', 2));
    }
}

// ============================================================
// directionName — Direction 枚举 → 中文名称
// ============================================================
QString PTZSerialPort::directionName(const Direction &dir) {
    static const auto map = buildDirecMap();
    return map.value(dir);
}

QMap<PTZSerialPort::Direction, QString> PTZSerialPort::buildDirecMap() {
    return {
        {Direction::Up, QStringLiteral("上")}, {Direction::RightUp, QStringLiteral("右上")},
        {Direction::Right, QStringLiteral("右")}, {Direction::RightDown, QStringLiteral("右下")},
        {Direction::Down, QStringLiteral("下")}, {Direction::LeftDown, QStringLiteral("左下")},
        {Direction::Left, QStringLiteral("左")}, {Direction::LeftUp, QStringLiteral("左上")},
    };
}
