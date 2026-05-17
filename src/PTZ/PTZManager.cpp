#include "PTZManager.h"
#include "PTZDevice.h"
#include "RUNManager/RunPlan.h"

PTZManager::PTZManager(PTZDevice &device, const AppStatusBar &appStatus, QObject *parent) : QObject(parent),
                                                                                            device_(device),
                                                                                            appStatus_(appStatus) {
    connect(&device_, &PTZDevice::angleRunFinished, this, &PTZManager::targetArrivedSlot);
    connect(&device_, &PTZDevice::connectionLost, this, &PTZManager::forceStop);
}

PTZManager::~PTZManager() = default;

bool PTZManager::tryLock(const Token token) {
    if (token_ != Token::Idle && token_ != token) {
        appStatus_.showMessage("PTZ 设备被占用");
        return false;
    }
    token_ = token;
    return true;
}

void PTZManager::release(const Token token) {
    if (token_ != token) {
        appStatus_.showMessage("PTZ 令牌不匹配");
        return;
    }
    device_.rawSend(PTZStaticToolkit::buildStop());
    device_.stopRun();
    token_ = Token::Idle;
    appStatus_.showMessage("云台已停止");
}

bool PTZManager::startRun(const Token token, std::shared_ptr<RunPlan> plan) const {
    if (token_ != token) {
        appStatus_.showMessage("PTZ 令牌无效");
        return false;
    }
    return device_.startRun(std::move(plan));
}

void PTZManager::forceStop() {
    device_.stopRun();
    token_ = Token::Idle;
}

bool PTZManager::startAngleTest(const double longitude, const double latitude) {
    if (!tryLock(Token::PTZAngleTest)) return false;
    return startRun(Token::PTZAngleTest, RunPlan::makePTZAngleTest(longitude, latitude));
}

bool PTZManager::startDirecTest(const PTZStaticToolkit::Direction direction, const int hSpeed, const int vSpeed) {
    if (!tryLock(Token::PTZDirecTest)) return false;
    return startRun(Token::PTZDirecTest, RunPlan::makePTZDirecTest(direction, hSpeed, vSpeed));
}

void PTZManager::stopTest() {
    if (token_ != Token::PTZAngleTest && token_ != Token::PTZDirecTest) { return; }
    release(token_);
}

void PTZManager::targetArrivedSlot(std::shared_ptr<RunPlan> plan) {
    emit runTargetArrived();
    Q_UNUSED(plan);
}
