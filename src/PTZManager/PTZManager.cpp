#include "PTZManager.h"

// ============================================================
// 构造 / 析构
// ============================================================
PTZManager::PTZManager(const AppStatusBar &appStatus, QObject *parent) : QObject(parent),
                                                                         serialPort_(
                                                                             new PTZSerialPort(appStatus, this)),
                                                                         appStatus_(appStatus) {
    connect(serialPort_, &PTZSerialPort::angleRunFinished, this, &PTZManager::targetArrivedSlot);
    connect(serialPort_, &PTZSerialPort::runAutoExit, this, &PTZManager::disconnectFromDevice);
}

PTZManager::~PTZManager() {
    // serialPort_ 是 QObject 子对象，由 Qt 析构树自动销毁
}

void PTZManager::targetArrivedSlot() {
    switch (runType_) {
        case RunType::Stopped: break;
        case RunType::Testing: emit testTargetArrived();
            break;
        case RunType::Running: emit runTargetArrived();
            break;
    }
}

// ============================================================
// 串口设备连接
// ============================================================
bool PTZManager::connectToDevice(const QString &portName, const QSerialPort::BaudRate &baudRate,
                                 const QSerialPort::DataBits &dataBits, const QSerialPort::StopBits &stopBits,
                                 const QSerialPort::Parity &parity) const {
    if (!serialPort_->connectToDevice(portName, baudRate, dataBits, stopBits, parity)) { return false; }
    appStatus_.showMessage("串口设备连接成功");
    return true;
}

void PTZManager::disconnectFromDevice() {
    serialPort_->disconnectFromDevice();
    appStatus_.showMessage("串口设备断开");

    switch (runType_) {
        case RunType::Stopped: break;
        case RunType::Testing: stopTest();
            break;
        case RunType::Running: stopRun();
            break;
    }
    emit runAutoExit();
}

// ============================================================
// 云台参数配置
// ============================================================
bool PTZManager::setPresetting(const int &presetting) const {
    if (!serialPort_->sendPresetting(static_cast<quint8>(presetting), true)) { return false; }
    appStatus_.showMessage(QString("设置预置位：%1").arg(presetting));
    return true;
}

bool PTZManager::recallPresetting(const int &presetting) const {
    if (!serialPort_->sendPresetting(static_cast<quint8>(presetting), false)) { return false; }
    appStatus_.showMessage(QString("召回预置位：%1").arg(presetting));
    return true;
}

bool PTZManager::setDeviceSelfCheck() const {
    if (!serialPort_->sendPresetting(0xd3, true)) { return false; }
    appStatus_.showMessage("开启自检");
    return true;
}

bool PTZManager::recallDeviceSelfCheck() const {
    if (!serialPort_->sendPresetting(0xd3, false)) { return false; }
    appStatus_.showMessage("关闭自检");
    return true;
}

bool PTZManager::angleRealTransBack() const {
    if (!serialPort_->sendPresetting(0xc8, true)) { return false; }
    appStatus_.showMessage("开启角度实时回传");
    return true;
}

bool PTZManager::angleManualTransBack() const {
    if (!serialPort_->sendPresetting(0xc8, false)) { return false; }
    appStatus_.showMessage("关闭角度实时回传");
    return true;
}

bool PTZManager::queryLongitude() const {
    if (!serialPort_->queryLongitude()) { return false; }
    appStatus_.showMessage("水平角度查询指令发送");
    return true;
}

bool PTZManager::queryLatitude() const {
    if (!serialPort_->queryLatitude()) { return false; }
    appStatus_.showMessage("垂直角度查询指令发送");
    return true;
}

// ============================================================
// 云台测试
// ============================================================
bool PTZManager::startTestTRY() const {

    if (runType_ != RunType::Stopped && runType_ != RunType::Testing) {
        appStatus_.showMessage("串口设备被占用，无法进行测试");
        return false;
    }
    return true;
}

bool PTZManager::startAngleTest(const double &longitude, const double &latitude) {
    if (!startTestTRY()) { return false; }
    if (!serialPort_->startAngleRun(longitude, latitude)) { return false; }
    runType_ = RunType::Testing;
    appStatus_.showMessage(QString("前往水平：%1° 垂直：%2°").arg(longitude, 0, 'f', 2).arg(latitude, 0, 'f', 2));
    return true;
}

bool PTZManager::startDirecTest(const PTZSerialPort::Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed) {
    if (!startTestTRY()) { return false; }
    if (!serialPort_->runToDirection(direction, hSpeed, vSpeed)) { return false; }
    runType_ = RunType::Testing;
    return true;
}

bool PTZManager::stopTest() {
    if (runType_ != RunType::Stopped && runType_ != RunType::Testing) {
        appStatus_.showMessage("串口设备被占用，无法停止测试");
        return false;
    }
    runType_ = RunType::Stopped;
    if (!serialPort_->stopRun()) { return false; }
    return true;
}

// ============================================================
// 正式运行
// ============================================================
bool PTZManager::startRunTRY() const {
    // if (!serialPort_->isConnected()) {
    //     appStatus_.showMessage("串口设备未连接，无法运行");
    //     return false;
    // }
    if (runType_ != RunType::Stopped && runType_ != RunType::Running) {
        appStatus_.showMessage("串口设备被占用，无法运行");
        return false;
    }
    return true;
}

bool PTZManager::startAngleRun(const double &longitude, const double &latitude) {
    if (!startRunTRY()) { return false; }
    if (!serialPort_->startAngleRun(longitude, latitude)) { return false; }
    runType_ = RunType::Running;
    appStatus_.showMessage(QString("前往水平：%1° 垂直：%2°").arg(longitude, 0, 'f', 2).arg(latitude, 0, 'f', 2));
    return true;
}
bool PTZManager::startDirecRun(const PTZSerialPort::Direction &direction, const quint8 &hSpeed, const quint8 &vSpeed) {
    if (!startRunTRY()) { return false; }
    if (!serialPort_->runToDirection(direction, hSpeed, vSpeed)) { return false; }
    runType_ = RunType::Testing;
    return true;
}

bool PTZManager::stopRun() {
    if (runType_ != RunType::Stopped && runType_ != RunType::Running) {
        appStatus_.showMessage("串口设备被占用，无法停止运行");
        return false;
    }
    runType_ = RunType::Stopped;
    if (!serialPort_->stopRun()) { return false; }
    return true;
}
