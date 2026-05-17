#include "PTZDevice.h"
#include <numeric>
#include <QtEndian>
#include "PTZStaticToolkit.h"
#include "RUNManager/RunPlan.h"

PTZDevice::PTZDevice(const AppStatusBar &appStatus, QObject *parent) : QThread(parent),
                                                                       appStatus_(appStatus) {
    connect(this, &PTZDevice::connectionError, this, &PTZDevice::disconnectFromDevice);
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
            if (const auto sum = std::accumulate(buffer_.cbegin() + 1, buffer_.cbegin() + 6, 0u) & 0xff; static_cast<quint8>(buffer_[6]) != sum) {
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
    stopRun();
    serialPort.close();
    emit connectionLost();
}

void PTZDevice::stop() {
    if (!isRunning()) { return; }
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

// ── 角度目标 ────────────────────────────────────────────────
bool PTZDevice::startRun(std::shared_ptr<RunPlan> plan) {
    if (!isRunning()) { appStatus_.showMessage("串口设备未连接，无法控制运行"); return false; }
    if (plan->ptzMode == RunPlan::PTZMode::Direc) {
        if (!rawSend(PTZStaticToolkit::buildDirecRun(plan->ptzDirec,
                static_cast<quint8>(plan->ptzHSpeed), static_cast<quint8>(plan->ptzVSpeed))))
            return false;
        appStatus_.showMessage(QString("方向测试：%1 H%2 V%3")
            .arg(PTZStaticToolkit::directionName(plan->ptzDirec)).arg(plan->ptzHSpeed).arg(plan->ptzVSpeed));
        return true;
    }
    cachedPlan_ = plan;
    const auto &ax = cachedPlan_->current();
    if (!rawSend(PTZStaticToolkit::buildAngleRunLongitude(ax.ptz.presetLongitude))) return false;
    if (!rawSend(PTZStaticToolkit::buildAngleRunLatitude(ax.ptz.presetLatitude))) return false;
    appStatus_.showMessage(QString("前往水平：%1° 垂直：%2°").arg(
        ax.ptz.presetLongitude, 0, 'f', 2).arg(ax.ptz.presetLatitude, 0, 'f', 2));
    return true;
}

void PTZDevice::stopRun() {
    rawSend(PTZStaticToolkit::buildStop());
    cachedPlan_ = nullptr;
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

    auto &[ptz, daq] = cachedPlan_->current();
    static constexpr double R = AppConfig::PTZMotor::robustAngle;
    if (realLongitude_ != lastLongitude_ || realLatitude_ != lastLatitude_) return;
    if (!(realLongitude_ < ptz.presetLongitude + R && realLongitude_ > ptz.presetLongitude - R)) return;
    if (!(realLatitude_ < ptz.presetLatitude + R && realLatitude_ > ptz.presetLatitude - R)) return;

    ptz.actualLongitude = realLongitude_;
    ptz.actualLatitude = realLatitude_;
    emit angleRunFinished(cachedPlan_);
}
