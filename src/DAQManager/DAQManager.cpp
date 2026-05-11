#include "DAQManager.h"
#include <QDateTime>

// ============================================================
// 构造 / 析构
// ============================================================

DAQManager::DAQManager(const AppStatusBar &appStatus, QObject *parent) : QObject(parent),
                                                                         appStatus_(appStatus),
                                                                         capture_(new DAQNPCapture(appStatus, this)) {
    // 接收状态异常
    connect(capture_, &DAQNPCapture::connectionLost, this, &DAQManager::allStop);
    connect(this, &DAQManager::testAutoStop, this, &DAQManager::stopTest);

    // 转发 oneSPECReceived
    connect(capture_, &DAQNPCapture::oneSPECReceived, this, &DAQManager::onReceiveFinished);
}

DAQManager::~DAQManager() = default;

// ============================================================
// 设备连接
// ============================================================
bool DAQManager::connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4, const int &hostPort,
                                 const quint32 &deviceIPv4, const int &devicePort) const {
    if (!capture_->connectToDevice(ifaceInfo, hostIPv4, static_cast<quint16>(hostPort), deviceIPv4,
                                   static_cast<quint16>(devicePort))) { return false; }
    appStatus_.showMessage("网络设备连接成功");
    return true;
}

void DAQManager::disconnectFromDevice() const {
    capture_->disconnectFromDevice();
    appStatus_.showMessage("网络设备已断开");
}

void DAQManager::allStop() {
    switch (runType_) {
        case RunType::Stopped: return;
        case RunType::Testing: {
            emit testAutoStop();
            break;
        }
        case RunType::Running: {
            emit runAutoStop();
            break;
        }
    }
    runType_ = RunType::Stopped;
}

// ============================================================
// 采集参数下发
// ============================================================
bool DAQManager::sendParamsToDevice(const int &gain, const int &maxValue, const int &durationSec) const {
    if (!capture_->sendParamsGain(static_cast<quint16>(gain))) { return false; }
    if (!capture_->sendParamsMaxValue(static_cast<quint16>(maxValue))) { return false; }
    if (!capture_->sendParamsDuration(static_cast<quint16>(durationSec))) { return false; }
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
    if (!startTestTRY()) { return false; }

    if (!capture_->startReceive(isLoop, saveDataFlag, durationSec, sessionName, sessionTime, longitude, latitude)) {
        return false;
    }
    appStatus_.showMessage("DAQ测试开始");
    runType_ = RunType::Testing;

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
    if (!startRunTRY()) { return false; }
    if (!capture_->startReceive(isLoop, saveDataFlag, durationSec, sessionName, sessionTime, longitude, latitude)) {
        return false;
    }

    runType_ = RunType::Running;
    appStatus_.showMessage("DAQ采集开始");
    return true;
}

bool DAQManager::stopRun() {
    if (runType_ != RunType::Stopped && runType_ != RunType::Running) {
        appStatus_.showMessage("网络设备被占用，无法停止采集");
        return false;
    }
    runType_ = RunType::Stopped;
    capture_->stopReceive();
    appStatus_.showMessage("DAQ采集已停止");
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
