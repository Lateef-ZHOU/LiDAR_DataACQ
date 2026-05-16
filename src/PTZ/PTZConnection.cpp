#include "PTZConnection.h"
#include <numeric>
#include "SignalHandle.h"

PTZConnection::PTZConnection(const AppStatusBar &appStatus, QObject *parent) : QThread(parent),
                                                                               appStatus_(appStatus) {
    connect(this, &PTZConnection::connectionError, this, &PTZConnection::disconnectFromDevice);
}

PTZConnection::~PTZConnection() { disconnectFromDevice(); }

// ReSharper disable once CppDFAConstantFunctionResult
bool PTZConnection::connectToDevice(const QString &portName, const QSerialPort::BaudRate baudRate,
                                    const QSerialPort::DataBits dataBits, const QSerialPort::StopBits stopBits,
                                    const QSerialPort::Parity parity) {
    // ReSharper disable once CppDFAConstantConditions
    // ReSharper disable once CppDFAUnreachableCode
    if (!openSerialPort(portName, baudRate, dataBits, stopBits, parity)) { return false; }
    appStatus_.setPTZSerialStatus(portName);
    appStatus_.showMessage("串口设备连接成功");
    return true;
}

void PTZConnection::disconnectFromDevice() {
    closeSerialPort();
    appStatus_.resetPTZSerialStatus();
    appStatus_.showMessage("串口设备已断开");
}

bool PTZConnection::rawSend(const QByteArray &data) {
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
void PTZConnection::run() {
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

    const auto readConn = connect(&serialPort, &QSerialPort::readyRead, &serialPort, [this, &serialPort] {
        while (serialPort.bytesAvailable() > 0) { buffer_.append(serialPort.readAll()); }
        // 提取完整 7-byte 帧
        while (buffer_.size() >= 7) {
            const int start = buffer_.indexOf('\xff');
            if (start < 0) {
                buffer_.clear();
                break;
            }
            if (start > 0) {
                buffer_.remove(0, start);
            }
            if (buffer_.size() < 7) { break; }

            const auto sum = std::accumulate(buffer_.cbegin() + 1, buffer_.cbegin() + 6,
                                             0u) & 0xff;
            if (static_cast<quint8>(buffer_[6]) != sum) {
                buffer_.remove(0, 1); // 校验失败，跳过前导 0xff
                continue;
            }
            emit frameReceived(buffer_.left(7));
            buffer_.remove(0, 7);
        }
    }, Qt::DirectConnection);

    const auto writeConn = connect(this, &PTZConnection::writeRequested, &serialPort,
                                   [&serialPort](const QByteArray &byteArray, SignalHandle *handle) {
                                       if (!handle) return;
                                       handle->setResult(serialPort.write(byteArray) != -1 && serialPort.flush());
                                   }, Qt::QueuedConnection);

    exec();
    disconnect(readConn);
    disconnect(writeConn);
    serialPort.close();
    emit connectionLost();
}

void PTZConnection::stop() {
    if (!isRunning()) return;
    quit();
    wait();
}

bool PTZConnection::openSerialPort(const QString &portName, const QSerialPort::BaudRate baudRate,
                                   const QSerialPort::DataBits dataBits, const QSerialPort::StopBits stopBits,
                                   const QSerialPort::Parity parity) {
    if (isRunning() && (cachedPortName_ != portName || cachedBaudRate_ != baudRate || cachedDataBits_ != dataBits ||
                        cachedStopBits_ != stopBits || cachedParity_ != parity)) closeSerialPort();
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

void PTZConnection::closeSerialPort() { stop(); }
