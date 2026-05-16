#include "RUNManager.h"
#include <QTimer>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "DAQ/DAQManager.h"
#include "PLTManager/DataProcessor.h"
#include "PTZ/PTZManager.h"

RUNManager::RUNManager(DAQManager &daq, PTZManager &ptz, DataProcessor &processor,
                       const AppStatusBar &appStatus, QObject *parent)
    : QObject(parent), daq_(daq), ptz_(ptz), processor_(processor), appStatus_(appStatus) {
    connect(&daq_, &DAQManager::runAutoStop, this, [this] {
        if (currentPlan_) tryCalculateWindProfile(currentPlan_);
        allStop();
    });
    connect(&ptz_, &PTZManager::runAutoStop, this, [this] {
        if (currentPlan_) tryCalculateWindProfile(currentPlan_);
        allStop();
    });
    connect(&daq_, &DAQManager::currentRunFinished, this, &RUNManager::onDAQFinished);
    connect(&ptz_, &PTZManager::runTargetArrived, this, &RUNManager::onPTZArrived);
    connect(&processor_, &DataProcessor::axisDataReady, this, &RUNManager::onAxisDataReady);
}

RUNManager::~RUNManager() = default;

// ── 通用启动 ────────────────────────────────────────────────
static bool startCommon(RUNManager *self, std::shared_ptr<RunPlan> plan) {
    if (self->currentPlan_) { self->appStatus_.showMessage("采集运行中，无法控制"); return false; }
    if (!self->daq_.startTRY()) return false;
    if (!self->ptz_.startTRY()) return false;
    self->currentPlan_ = plan;
    if (!self->ptz_.startAngle(plan)) {
        self->currentPlan_.reset(); return false;
    }
    return true;
}

bool RUNManager::startFixedAxis(const double hAngle, const double vAngle, const int durationSec) {
    return startCommon(this, RunPlan::makeFixedAxis(hAngle, vAngle, durationSec));
}

bool RUNManager::startManualFourAxis(const double h1, const double h2, const double h3, const double h4,
                                     const double vAngle, const int durationSec) {
    return startCommon(this, RunPlan::makeManualFourAxis(h1, h2, h3, h4, vAngle, durationSec));
}

bool RUNManager::startOffsetFourAxis(const double offset, const double vAngle, const int durationSec) {
    return startCommon(this, RunPlan::makeOffsetFourAxis(offset, vAngle, durationSec));
}

void RUNManager::stopFixedAxis()   { allStop(); }
void RUNManager::stopManualFourAxis() { allStop(); }
void RUNManager::stopOffsetFourAxis() { allStop(); }

// ── PTZ 到达 → 等待 → 踢给 DAQ ──────────────────────────────
void RUNManager::onPTZArrived() {
    if (!currentPlan_) return;
    QTimer::singleShot(currentPlan_->durationSec * 1000, this, [this] { kickToDAQ(); });
}

void RUNManager::kickToDAQ() const {
    if (!currentPlan_) return;
    currentPlan_->isLoop = false;
    currentPlan_->saveData = true;
    processor_.setCurrentPlan(currentPlan_);
    daq_.start(currentPlan_);
}

// ── DAQ 完成 → 等待 DataProcessor 填数据 ───────────────────
void RUNManager::onDAQFinished() {
    // DataProcessor will emit axisDataReady when done
}

// ── 一轴数据到齐 → 计数 → 下一轴 / 算风廓 ─────────────────
void RUNManager::onAxisDataReady(const std::shared_ptr<RunPlan> plan) {
    if (!currentPlan_ || plan != currentPlan_) return;

    // 累积风廓原始数据
    auto &ax = plan->current();
    if (ax.dataReady()) {
        plan->homWindPoints.append({ax.actualLongitude, ax.actualLatitude, ax.homWS, ax.homCNR});
        plan->cdlWindPoints.append({ax.actualLongitude, ax.actualLatitude, ax.cdlWS, ax.cdlCNR});
    }

    if (plan->Count()) {
        tryCalculateWindProfile(plan);
        // 开启新一轮
        plan->sessionTime = QDateTime::currentDateTime();
        plan->currentAxis = 0;
    }

    if (!goToNextAxis()) {
        appStatus_.showMessage("采集中止"); allStop();
    }
}

bool RUNManager::goToNextAxis() {
    if (!currentPlan_ || currentPlan_->isComplete()) return false;
    return ptz_.startAngle(currentPlan_);
}

void RUNManager::allStop() {
    daq_.stopRun();
    ptz_.stopRun();
    processor_.setCurrentPlan(nullptr);
    currentPlan_.reset();
}

void RUNManager::tryCalculateWindProfile(const std::shared_ptr<RunPlan> plan) {
    using namespace AppConfig::DataProcessConfig;
    if (plan->homWindPoints.size() < 4) { plan->homWindPoints.clear(); plan->cdlWindPoints.clear(); return; }
    plan->homProfile = PLTStaticToolkit::CalcWindProfile(plan->homWindPoints, homDBinDist);
    plan->cdlProfile = PLTStaticToolkit::CalcWindProfile(plan->cdlWindPoints, cdlDBinDist);
    const QString stem = plan->fileStem();
    if (plan->homProfile) emit windProfileReady(plan->homProfile, stem + "_hom_wind");
    if (plan->cdlProfile) emit windProfileReady(plan->cdlProfile, stem + "_cdl_wind");
    plan->homWindPoints.clear();
    plan->cdlWindPoints.clear();
}
