#include "DAQManager.h"
#include "DAQConnection.h"
#include "DAQPacketReceiver.h"
#include "RUNManager/RunPlan.h"

DAQManager::DAQManager(DAQConnection &connection, DAQPacketReceiver &receiver,
                       const AppStatusBar &appStatus, QObject *parent)
    : QObject(parent), connection_(connection), receiver_(receiver), appStatus_(appStatus) {
    connect(&connection_, &DAQConnection::connectionLost, this, &DAQManager::allStop);
    connect(this, &DAQManager::testAutoStop, this, &DAQManager::stop);
    connect(&receiver_, &DAQPacketReceiver::receiveFinished, this, &DAQManager::onReceiveFinished);
    connect(&receiver_, &DAQPacketReceiver::specFrameReceived, &appStatus_, &AppStatusBar::setDAQReceiveStatus);
}

DAQManager::~DAQManager() = default;

void DAQManager::allStop() {
    switch (runType_) {
        case RunType::Stopped: return;
        case RunType::Testing: emit testAutoStop(); break;
        case RunType::Running: emit runAutoStop(); break;
    }
    runType_ = RunType::Stopped;
}

// ── 统一 TRY ────────────────────────────────────────────────
bool DAQManager::startTRY() const {
    if (!receiver_.startReceiveTRY()) return false;
    if (runType_ != RunType::Stopped) {
        appStatus_.showMessage("网络设备被占用，无法开始采集");
        return false;
    }
    return true;
}

// ── 统一 start ──────────────────────────────────────────────
bool DAQManager::start(std::shared_ptr<RunPlan> plan) {
    if (!startTRY()) return false;
    const auto &ax = plan->current();
    if (!receiver_.startReceive(plan->isLoop, plan->saveData, plan->durationSec,
                                plan->sessionName, plan->sessionTime,
                                ax.presetLongitude, ax.presetLatitude))
        return false;
    runType_ = (plan->mode == RunPlan::DAQTest) ? RunType::Testing : RunType::Running;
    appStatus_.showMessage((plan->mode == RunPlan::DAQTest) ? "DAQ测试开始" : "DAQ采集开始");
    return true;
}

// ── 统一 stop ───────────────────────────────────────────────
bool DAQManager::stop() {
    if (runType_ == RunType::Stopped) return false;
    runType_ = RunType::Stopped;
    receiver_.stopReceive();
    appStatus_.showMessage("DAQ已停止");
    return true;
}

void DAQManager::onReceiveFinished() {
    switch (runType_) {
        case RunType::Stopped: break;
        case RunType::Testing: emit currentTestFinished(); break;
        case RunType::Running: emit currentRunFinished(); break;
    }
}
