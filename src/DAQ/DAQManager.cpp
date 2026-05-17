#include "DAQManager.h"
#include "DAQDevice.h"
#include "RUNManager/RunPlan.h"

DAQManager::DAQManager(DAQDevice &device, const AppStatusBar &appStatus, QObject *parent)
    : QObject(parent), device_(device), appStatus_(appStatus) {
    connect(&device_, &DAQDevice::connectionLost, this, &DAQManager::forceStop);
}

DAQManager::~DAQManager() = default;

bool DAQManager::tryLock(const Token token) {
    if (token_ != Token::Idle && token_ != token) { appStatus_.showMessage("DAQ 设备被占用"); return false; }
    token_ = token; return true;
}

void DAQManager::release(const Token token) {
    if (token_ != token) { appStatus_.showMessage("DAQ 令牌不匹配"); return; }
    device_.stopReceive();
    token_ = Token::Idle;
    appStatus_.showMessage("DAQ 已停止");
}

bool DAQManager::start(const Token token, const std::shared_ptr<RunPlan> &plan) const {
    if (token_ != token) { appStatus_.showMessage("DAQ 令牌无效"); return false; }
    if (!device_.startReceive(plan)) return false;
    appStatus_.showMessage("DAQ采集开始");
    return true;
}

void DAQManager::forceStop() {
    device_.stopReceive();
    token_ = Token::Idle;
}

bool DAQManager::startTest(const bool saveData, const int durationSec, const double longitude, const double latitude) {
    if (!tryLock(Token::DAQTest)) return false;
    return start(Token::DAQTest, RunPlan::makeDAQTest(saveData, durationSec, longitude, latitude));
}

void DAQManager::stopTest() { release(Token::DAQTest); }
