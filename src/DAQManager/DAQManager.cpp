#include "DAQManager.h"
#include <QDateTime>

// ============================================================
// 构造 / 析构
// ============================================================

DAQManager::DAQManager(const AppStatusBar &appStatus, QObject *parent) : QObject(parent),
                                                                         appStatus_(appStatus),
                                                                         capture_(new DAQNPCapture(appStatus, this)) {
    // 网络异常断开
    connect(capture_, &DAQNPCapture::runAutoExit, this, &DAQManager::disconnectFromDevice);

    // 转发 oneSPECReceived
    connect(capture_, &DAQNPCapture::oneSPECReceived, this, &DAQManager::onReceiveFinished);
}

DAQManager::~DAQManager() {
    // capture_ 是 QObject 子对象，由 Qt 析构树自动销毁
}

// ============================================================
// 设备连接
// ============================================================
bool DAQManager::connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4,
                                 const quint16 &hostPort, const quint32 &deviceIPv4, const quint16 &devicePort) const {
    if (!capture_->connectToDevice(ifaceInfo, hostIPv4, hostPort, deviceIPv4, devicePort)) { return false; }
    appStatus_.showMessage("网络设备连接成功");
    return true;
}

void DAQManager::disconnectFromDevice() {
    capture_->disconnectFromDevice();
    appStatus_.showMessage("网络设备已断开");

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
// 采集参数下发
// ============================================================
bool DAQManager::sendParamsToDevice(const quint16 &gain, const quint16 &maxValue, const quint16 &durationSec) const {
    if (!capture_->sendParamsGain(gain)) { return false; }
    if (!capture_->sendParamsMaxValue(maxValue)) { return false; }
    if (!capture_->sendParamsDuration(durationSec)) { return false; }
    appStatus_.showMessage("采集卡参数发送成功");
    return true;
}

// ============================================================
// 采集测试
// ============================================================
bool DAQManager::startTestTRY() const {
    if (!capture_->startReceiveTRY()) { return false; }
    if (runType_ != RunType::Stopped && runType_ != RunType::Testing) {
        appStatus_.showMessage("网络设备被占用，无法开始DAQ测试");
        return false;
    }
    return true;
}

bool DAQManager::startTest(const bool &isLoop, const bool &saveDataFlag, const int &durationSec,
                           const QString &sessionName, const QDateTime &sessionTime, const double &longitude,
                           const double &latitude) {
    if (startTestTRY()) { return false; }

    if (!capture_->startReceive(isLoop, saveDataFlag, durationSec, sessionName, sessionTime, longitude, latitude)) {
        return false;
    }

    runType_ = RunType::Testing;
    appStatus_.showMessage("开始DAQ测试");
    return true;
}

bool DAQManager::stopTest() {
    if (runType_ != RunType::Stopped && runType_ != RunType::Testing) {
        appStatus_.showMessage("网络设备被占用，无法停止DAQ测试");
        return false;
    }
    runType_ = RunType::Stopped;
    capture_->stopReceive();
    appStatus_.showMessage("DAQ测试已停止");
    return true;
}

// ============================================================
// 正式采集
// ============================================================
bool DAQManager::startRunTRY() const {
    if (!capture_->startReceiveTRY()) { return false; }
    if (runType_ != RunType::Stopped && runType_ != RunType::Running) {
        appStatus_.showMessage("网络设备被占用，无法开始采集");
        return false;
    }
    return true;
}

bool DAQManager::startRun(const bool &isLoop, const bool &saveDataFlag, const int &durationSec,
                          const QString &sessionName, const QDateTime &sessionTime, const double &longitude,
                          const double &latitude) {
    if (startRunTRY()) { return false; }
    if (!capture_->startReceive(isLoop, saveDataFlag, durationSec, sessionName, sessionTime, longitude, latitude)) {
        return false;
    }

    runType_ = RunType::Running;
    appStatus_.showMessage("开始采集");
    return true;
}

bool DAQManager::stopRun() {
    if (runType_ != RunType::Stopped && runType_ != RunType::Running) {
        appStatus_.showMessage("网络设备被占用，无法停止采集");
        return false;
    }
    runType_ = RunType::Stopped;
    capture_->stopReceive();
    appStatus_.showMessage("采集已停止");
    return true;
}

// ============================================================
// onReceiveFinished — 分发测试完成 / 正式采集完成信号
// ============================================================
void DAQManager::onReceiveFinished() {
    switch (runType_) {
        case RunType::Stopped: break;
        case RunType::Testing: emit currentTestFinished();
            break;
        case RunType::Running: emit currentRunFinished();
            break;
    }
}
