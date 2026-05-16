#include "PTZManager.h"
#include "PTZConnection.h"
#include "PTZPacketReceiver.h"
#include "RUNManager/RunPlan.h"

PTZManager::PTZManager(PTZConnection &connection, PTZPacketBuilder &builder,
                       PTZPacketReceiver &receiver, const AppStatusBar &appStatus, QObject *parent)
    : QObject(parent), connection_(connection), builder_(builder), receiver_(receiver), appStatus_(appStatus) {
    connect(&receiver_, &PTZPacketReceiver::angleRunFinished, this, &PTZManager::targetArrivedSlot);
    connect(&receiver_, &PTZPacketReceiver::positionUpdated, &appStatus_, &AppStatusBar::setPTZReceiveStatus);
    connect(&connection_, &PTZConnection::connectionLost, this, &PTZManager::allStop);
    connect(this, &PTZManager::testTargetArrived, this, &PTZManager::stop);
    connect(this, &PTZManager::testAutoStop, this, &PTZManager::stop);
}

PTZManager::~PTZManager() = default;

void PTZManager::setCurrentPlan(std::shared_ptr<RunPlan> plan) { currentPlan_ = std::move(plan); }

void PTZManager::targetArrivedSlot(const double longitude, const double latitude) {
    if (currentPlan_) {
        currentPlan_->current().setActualPosition(longitude, latitude);
    }
    switch (runType_) {
        case RunType::Stopped: break;
        case RunType::Testing: emit testTargetArrived(); break;
        case RunType::Running: emit runTargetArrived(); break;
    }
}

void PTZManager::allStop() {
    switch (runType_) {
        case RunType::Stopped: return;
        case RunType::Testing: emit testAutoStop(); break;
        case RunType::Running: emit runAutoStop(); break;
    }
    runType_ = RunType::Stopped;
}

// ── 统一 TRY ────────────────────────────────────────────────
bool PTZManager::startTRY() const {
    if (!connection_.isRunning()) {
        appStatus_.showMessage("串口设备未连接，不能控制运行");
        return false;
    }
    if (runType_ != RunType::Stopped) {
        appStatus_.showMessage("串口设备被占用");
        return false;
    }
    return true;
}

// ── 角度运转（test / run 统一，plan 区分）─────────────────
bool PTZManager::startAngle(const std::shared_ptr<RunPlan> &plan) {
    if (!startTRY()) return false;
    currentPlan_ = plan;
    const auto &ax = plan->current();
    receiver_.setAngleTarget(ax.presetLongitude, ax.presetLatitude);
    if (!builder_.startAngleRun(ax.presetLongitude, ax.presetLatitude)) {
        currentPlan_.reset(); return false;
    }
    runType_ = plan->mode == RunPlan::PTZAngleTest ? RunType::Testing : RunType::Running;
    appStatus_.showMessage(QString("前往水平：%1° 垂直：%2°").arg(
        ax.presetLongitude, 0, 'f', 2).arg(ax.presetLatitude, 0, 'f', 2));
    return true;
}

// ── 方向运转 ────────────────────────────────────────────────
bool PTZManager::startDirec(const PTZPacketBuilder::Direction direction, const int hSpeed, const int vSpeed) {
    if (!startTRY()) return false;
    receiver_.setDirecRun();
    if (!builder_.startDirecRun(direction, static_cast<quint8>(hSpeed), static_cast<quint8>(vSpeed)))
        return false;
    runType_ = RunType::Testing;
    appStatus_.showMessage(
        QString("方向测试：%1 H%2 V%3").arg(PTZPacketBuilder::directionName(direction)).arg(hSpeed).arg(vSpeed));
    return true;
}

// ── 统一 stop ───────────────────────────────────────────────
bool PTZManager::stop() {
    if (runType_ == RunType::Stopped) return false;
    runType_ = RunType::Stopped;
    builder_.stopRun();
    receiver_.stopRun();
    currentPlan_.reset();
    appStatus_.showMessage("云台已停止");
    return true;
}
