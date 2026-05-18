#include "PTZDevice.h"
#include <numeric>
#include <QtEndian>
#include "PTZStaticToolkit.h"

PTZDevice::PTZDevice(const AppStatusBar &appStatus, QObject *parent) : QThread(parent),
                                                                       appStatus_(appStatus) {
    connect(this, &PTZDevice::connectionError, this, &PTZDevice::disconnectFromDevice);
    connect(this, &PTZDevice::runFinished, this, &PTZDevice::doStopRun);
}

PTZDevice::~PTZDevice() { disconnectFromDevice(); }

// ── 连接 ────────────────────────────────────────────────────
bool PTZDevice::connectToDevice(const QString &portName, const QSerialPort::BaudRate baudRate,
                                const QSerialPort::DataBits dataBits, const QSerialPort::StopBits stopBits,
                                const QSerialPort::Parity parity) {
    if (!openSerialPort(portName, baudRate, dataBits, stopBits, parity)) return false;
    appStatus_.setPTZSerialStatus(portName);
    appStatus_.showMessage("串口设备连接成功");
    return true;
}

void PTZDevice::disconnectFromDevice() {
    closeSerialPort();
    appStatus_.resetPTZSerialStatus();
    appStatus_.showMessage("串口设备已断开");
}

bool PTZDevice::rawSend(const QByteArray &data) {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，无法发送");
        return false;
    }
    SignalHandle handle;
    emit writeRequested(data, &handle);
    if (!handle.waitForResult()) {
        appStatus_.showMessage("串口写入失败");
        return false;
    }
    return true;
}

// ── 令牌鉴权 ────────────────────────────────────────────────
bool PTZDevice::tryLock(std::shared_ptr<const PlanToken> token) {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，无法发送");
        return false;
    }
    if (cachedToken_ && cachedToken_ != token) {
        appStatus_.showMessage("PTZ 设备被占用");
        return false;
    }
    cachedToken_ = std::move(token);
    tokenConnection_ = connect(cachedToken_.get(), &QObject::destroyed, this, [this] { doRelease(); });
    return true;
}

void PTZDevice::release(std::shared_ptr<const PlanToken> token) {
    if (!cachedToken_ || cachedToken_ != token) return;
    doRelease();
}

void PTZDevice::doRelease() {
    if (!cachedToken_) { return; }
    disconnect(tokenConnection_);
    cachedToken_.reset();
    doStopRun();
}

// ── QThread::run ──────────────────────────────────────────────
void PTZDevice::run() {
    QSerialPort serialPort(cachedPortName_);
    serialPort.setBaudRate(cachedBaudRate_);
    serialPort.setDataBits(cachedDataBits_);
    serialPort.setStopBits(cachedStopBits_);
    serialPort.setParity(cachedParity_);
    if (!serialPort.open(QSerialPort::OpenModeFlag::ReadWrite)) {
        appStatus_.showMessage("串口设备连接失败");
        emit connectionError();
        return;
    }

    connect(&serialPort, &QSerialPort::readyRead, &serialPort, [this, &serialPort] {
        while (serialPort.bytesAvailable() > 0) buffer_.append(serialPort.readAll());
        while (buffer_.size() >= 7) {
            const int start = buffer_.indexOf('\xff');
            if (start < 0) {
                buffer_.clear();
                break;
            }
            if (start > 0) buffer_.remove(0, start);
            if (buffer_.size() < 7) break;
            if (const auto sum = std::accumulate(buffer_.cbegin() + 1, buffer_.cbegin() + 6, 0u) & 0xff;
                static_cast<quint8>(buffer_[6]) != sum) {
                buffer_.remove(0, 1);
                continue;
            }
            onFrameReceived(buffer_.left(7));
            buffer_.remove(0, 7);
        }
    }, Qt::DirectConnection);

    connect(this, &PTZDevice::writeRequested, &serialPort, [&serialPort](const QByteArray &ba, SignalHandle *h) {
        if (!h) return;
        h->setResult(serialPort.write(ba) != -1 && serialPort.flush());
    }, Qt::QueuedConnection);

    exec();
    doStopRun();
    serialPort.close();
    doRelease();
}

void PTZDevice::stop() {
    if (!isRunning()) return;
    quit();
    wait();
}

// ── 串口打开/关闭 ───────────────────────────────────────────
bool PTZDevice::openSerialPort(const QString &portName, const QSerialPort::BaudRate baudRate,
                               const QSerialPort::DataBits dataBits, const QSerialPort::StopBits stopBits,
                               const QSerialPort::Parity parity) {
    if (isRunning() && (portName != cachedPortName_ || baudRate != cachedBaudRate_ || dataBits != cachedDataBits_ ||
                        stopBits != cachedStopBits_ || parity != cachedParity_)) closeSerialPort();
    if (!isRunning()) {
        cachedPortName_ = portName;
        cachedBaudRate_ = baudRate;
        cachedDataBits_ = dataBits;
        cachedStopBits_ = stopBits;
        cachedParity_ = parity;
        start();
    }
    return true;
}

void PTZDevice::closeSerialPort() { stop(); }

// ── 运行控制 ────────────────────────────────────────────────
bool PTZDevice::startRun(PTZRunPlan plan) {
    if (!isRunning()) {
        appStatus_.showMessage("串口设备未连接，无法控制运行");
        return false;
    }
    if (!tryLock(std::shared_ptr(plan.token))) { return false; }
    switch (plan.mode) {
        case PTZRunPlan::Mode::Stop: doStopRun();
            emit runFinished(std::move(plan));
            return true;
        case PTZRunPlan::Mode::Direc: {
            if (!rawSend(PTZStaticToolkit::buildDirecRun(plan.direc, plan.hSpeed, plan.vSpeed))) return false;
            appStatus_.showMessage(
                QString("方向测试：%1 H%2 V%3").arg(PTZStaticToolkit::directionName(plan.direc)).arg(plan.hSpeed).arg(
                    plan.vSpeed));
            break;
        }
        case PTZRunPlan::Mode::Angle: {
            if (!rawSend(PTZStaticToolkit::buildAngleRunLongitude(plan.presetLongitude)) || !rawSend(
                    PTZStaticToolkit::buildAngleRunLatitude(plan.presetLatitude))) return false;
            cachedPlan_.emplace(std::move(plan));
            appStatus_.showMessage(
                QString("前往水平：%1° 垂直：%2°").arg(cachedPlan_->presetLongitude, 0, 'f', 2).arg(
                    cachedPlan_->presetLatitude, 0, 'f', 2));
            break;
        }
    }
    return true;
}

void PTZDevice::stopRun(const std::shared_ptr<const PlanToken> &token) {
    if (!cachedToken_ || cachedToken_ != token) return;
    doStopRun();
}

void PTZDevice::doStopRun() {
    rawSend(PTZStaticToolkit::buildStop());
    cachedPlan_.reset();
}

// ── 帧解析 ──────────────────────────────────────────────────
void PTZDevice::onFrameReceived(const QByteArray &frame) {
    switch (static_cast<quint8>(frame[3])) {
        case 0x59: lastLongitude_ = realLongitude_;
            realLongitude_ = PTZStaticToolkit::Code2Longitude(qFromBigEndian<quint16>(frame.constData() + 4));
            break;
        case 0x5b: lastLatitude_ = realLatitude_;
            realLatitude_ = PTZStaticToolkit::Code2Latitude(qFromBigEndian<quint16>(frame.constData() + 4));
            break;
        default: return;
    }
    appStatus_.setPTZReceiveStatus(realLongitude_, realLatitude_);
    if (!cachedPlan_) return;

    static constexpr double R = AppConfig::PTZMotor::robustAngle;
    if (realLongitude_ != lastLongitude_ || realLatitude_ != lastLatitude_) return;
    if (!(realLongitude_ < cachedPlan_->presetLongitude + R && realLongitude_ > cachedPlan_->presetLongitude -
          R)) return;
    if (!(realLatitude_ < cachedPlan_->presetLatitude + R && realLatitude_ > cachedPlan_->presetLatitude - R)) return;

    cachedPlan_->actualLongitude = std::make_shared<const double>(realLongitude_);
    cachedPlan_->actualLatitude = std::make_shared<const double>(realLatitude_);
    emit angleReached(cachedPlan_->makeResult());
}
