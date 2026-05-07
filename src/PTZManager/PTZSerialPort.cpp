#include "PTZSerialPort.h"
#include <numeric>

// 目标角度到达容差（0.1° = 10 centi-degrees，与 AppConfig::PTZMotor::robustAngle 一致）
// static constexpr quint16 kRobustAngle = 10;

// ============================================================
// 构造 / 析构
// ============================================================
PTZSerialPort::PTZSerialPort(const AppStatusBar &appStatus, QObject *parent)
    : QThread(parent), appStatus_(appStatus) {
    connect(this, &PTZSerialPort::runAutoExit, this, &PTZSerialPort::disconnectFromDevice);
}

PTZSerialPort::~PTZSerialPort() {
    disconnectFromDevice();
}

bool PTZSerialPort::connectToDevice(const QString &portName, const QSerialPort::BaudRate baudRate,
                                    const QSerialPort::DataBits dataBits, const QSerialPort::StopBits stopBits,
                                    const QSerialPort::Parity parity) {
    // 参数变更时先断开旧连接
    if (isRunning()&& (cachedPortName_ != portName || cachedBaudRate_ != baudRate || cachedDataBits_ != dataBits
                                 || cachedStopBits_ != stopBits || cachedParity_ != parity)) {
        disconnectFromDevice();
    }

    if (!isRunning()) {
        cachedPortName_ = portName;
        cachedBaudRate_ = baudRate;
        cachedDataBits_ = dataBits;
        cachedStopBits_ = stopBits;
        cachedParity_ = parity;
        start();
    }

    appStatus_.setPTZSerialStatus(cachedPortName_);
    return true;
}

void PTZSerialPort::disconnectFromDevice() {
    if (isRunning()) {
        quit();
        wait();
    }
    appStatus_.resetPTZSerialStatus();
}

// ============================================================
// QThread::run — 串口事件循环
// ============================================================
void PTZSerialPort::run() {
    const QObject contextObj;
    QSerialPort serialPort(portName_);
    serialPort.setBaudRate(baudRate_);
    serialPort.setDataBits(dataBits_);
    serialPort.setStopBits(stopBits_);
    serialPort.setParity(parity_);

    if (!serialPort.open(QSerialPort::OpenModeFlag::ReadWrite)) {
        appStatus_.showMessage("串口设备连接失败");
        emit runAutoExit();
        return;
    }

    const QMetaObject::Connection readConnection = QObject::connect(
        &serialPort, &QSerialPort::readyRead, &contextObj,
        [this, &serialPort]() { readDataSlot(serialPort); }, Qt::DirectConnection);

    const QMetaObject::Connection writeConnection = QObject::connect(
        this, &PTZSerialPort::writeData, &contextObj,
        [&serialPort](const QByteArray &byteArray) {
            serialPort.write(byteArray);
            serialPort.flush();
        },
        Qt::QueuedConnection);

    QThread::exec();

    QObject::disconnect(readConnection);
    QObject::disconnect(writeConnection);
    serialPort.close();
}
bool PTZSerialPort::openSerialPort(const QString &portName, QSerialPort::BaudRate baudRate, QSerialPort::DataBits dataBits,
                     QSerialPort::StopBits stopBits, QSerialPort::Parity parity)
{}
void PTZSerialPort::closeSerialPort(){}


// ============================================================
// 指令下发
// ============================================================
bool PTZSerialPort::sendPresetting(const quint8 &presetting, const bool &settingFlag) const {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能设置预置位");
        return false;
    }
    quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x00, 0x00};
    byteArray[3] = settingFlag ? 0x03 : 0x07;
    byteArray[5] = presetting;
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    emit writeData(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
    return true;
}
bool PTZSerialPort::startAngleRunTRY()const {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能控制角度运行");
        return false;
    }
    return true;
}

bool PTZSerialPort::startAngleRun(const double &longitude, const double &latitude) {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能控制角度运行");
        return false;
    }
    const auto longCenti = static_cast<quint16>(longitude * 100.0 + 0.5);
    const auto latCenti = static_cast<quint16>(latitude * 100.0 + 0.5);
    targetLongitude_.store(longCenti, std::memory_order_relaxed);
    targetLatitude_.store(latCenti, std::memory_order_relaxed);

    // 发送水平角度
    quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x4b};
    const quint16 longitudeCode = PTZStaticToolkit::Longitude2Code(longCenti);
    byteArray[4] = static_cast<quint8>(longitudeCode >> 8 & 0xff);
    byteArray[5] = static_cast<quint8>(longitudeCode & 0xff);
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    emit writeData(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));

    // 发送垂直角度
    byteArray[3] = 0x4d;
    const quint16 latitudeCode = PTZStaticToolkit::Latitude2Code(latCenti);
    byteArray[4] = static_cast<quint8>(latitudeCode >> 8 & 0xff);
    byteArray[5] = static_cast<quint8>(latitudeCode & 0xff);
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    emit writeData(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));

    targetCheckFlag_.store(true, std::memory_order_relaxed);
    return true;
}

bool PTZSerialPort::sendGoToDirection(const Direction direction, const quint8 hSpeed, const quint8 vSpeed) {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能控制方向运行");
        return false;
    }
    targetCheckFlag_.store(false, std::memory_order_relaxed);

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
    emit writeData(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
    return true;
}

bool PTZSerialPort::sendQueryLongitude() const {
    if (!QThread::isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能查询水平角度");
        return false;
    }
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x51, 0x00, 0x00, 0x52};
    emit writeData(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
    return true;
}

bool PTZSerialPort::sendQueryLatitude() const {
    if (!QThread::isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能查询垂直角度");
        return false;
    }
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x53, 0x00, 0x00, 0x54};
    emit writeData(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
    return true;
}

bool PTZSerialPort::sendStop() const {
    if (!QThread::isRunning()) {
        return false;
    }
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x01};
    emit writeData(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
    return true;
}

// ============================================================
// readDataSlot — 帧解析（在串口线程内由 readyRead 触发）
// ============================================================
void PTZSerialPort::readDataSlot(QSerialPort &serialPort) {
    while (serialPort.bytesAvailable() > 0) {
        if (bufferFilledFlag_ && serialPort.read(reinterpret_cast<char *>(&readBuffer_[6]), 1) == 1) {
            // Buffer 满，续读 1 字节 → 进入帧判断
        } else if (!bufferFilledFlag_ && serialPort.bytesAvailable() >= 7
                   && serialPort.read(reinterpret_cast<char *>(readBuffer_), 7) == 7) {
            bufferFilledFlag_ = true;
        } else {
            return;
        }

        // 帧头 + 校验和检查
        if ((readBuffer_[0] != 0xff)
            || (std::accumulate(readBuffer_ + 1, readBuffer_ + 6, 0u) & 0xff) != readBuffer_[6]) {
            std::memmove(readBuffer_, readBuffer_ + 1, 6);
            continue;
        }

        // 完整帧 — 解析
        bufferFilledFlag_ = false;
        switch (readBuffer_[3]) {
            case 0x59: {
                lastLongitude_ = realLongitude_;
                const quint16 code = static_cast<quint16>(readBuffer_[4] * 256 + readBuffer_[5]);
                realLongitude_ = PTZStaticToolkit::Code2Longitude(code);
                break;
            }
            case 0x5b: {
                lastLatitude_ = realLatitude_;
                const quint16 code = static_cast<quint16>(readBuffer_[4] * 256 + readBuffer_[5]);
                realLatitude_ = PTZStaticToolkit::Code2Latitude(code);
                break;
            }
            default: return;
        }

        const double longitudeDeg = realLongitude_ / 100.0;
        const double latitudeDeg = realLatitude_ / 100.0;
        appStatus_.setPTZReceiveStatus(longitudeDeg, latitudeDeg);

        if (targetCheckFlag_ && realLongitude_ == lastLongitude_ && realLatitude_ == lastLatitude_
            && realLongitude_ < targetLongitude_ + kRobustAngle
            && realLongitude_ > targetLongitude_ - kRobustAngle
            && realLatitude_ < targetLatitude_ + kRobustAngle
            && realLatitude_ > targetLatitude_ - kRobustAngle) {
            targetCheckFlag_.store(false, std::memory_order_relaxed);
            emit targetArrived(longitudeDeg, latitudeDeg);
            appStatus_.showMessage(QString("到达水平：%1° 垂直：%2°").arg(longitudeDeg, 0, 'f', 2).arg(
                latitudeDeg, 0, 'f', 2));
        }
    }
}
