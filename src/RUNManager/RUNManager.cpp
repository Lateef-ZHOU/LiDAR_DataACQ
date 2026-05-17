#include "RUNManager.h"
#include <QTimer>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "DAQ/DAQManager.h"
#include "PLTManager/DataProcessor.h"
#include "PLTManager/DataSaver.h"
#include "PTZ/PTZManager.h"

RUNManager::RUNManager(DAQManager &daq, PTZManager &ptz, DataProcessor &processor,
                       const AppStatusBar &appStatus, QObject *parent)
    : QObject(parent), daq_(daq), ptz_(ptz), processor_(processor), appStatus_(appStatus) {
    connect(&ptz_, &PTZManager::runTargetArrived, this, &RUNManager::onPTZArrived);
    connect(&processor_, &DataProcessor::axisDataReady, this, &RUNManager::onAxisDataReady);
}

RUNManager::~RUNManager() = default;
void RUNManager::setDataSaver(DataSaver *saver) { dataSaver_ = saver; }

// ── 通用启动 ────────────────────────────────────────────────
static bool startCommon(RUNManager *self, std::shared_ptr<RunPlan> plan) {
    if (self->currentPlan_) { self->appStatus_.showMessage("采集运行中，无法控制"); return false; }
    if (!self->daq_.tryLock(DAQManager::Token::Run)) return false;
    if (!self->ptz_.tryLock(PTZManager::Token::Run)) { self->daq_.release(DAQManager::Token::Run); return false; }
    self->currentPlan_ = plan;
    self->homWindPoints_.clear(); self->cdlWindPoints_.clear();
    if (self->dataSaver_) self->dataSaver_->watch(plan);
    if (!self->ptz_.startRun(PTZManager::Token::Run, plan)) { self->currentPlan_.reset(); return false; }
    return true;
}

bool RUNManager::startFixedAxis(const double h, const double v, const int d) { return startCommon(this, RunPlan::makeFixedAxis(h, v, d)); }
bool RUNManager::startManualFourAxis(const double h1, const double h2, const double h3, const double h4, const double v, const int d) { return startCommon(this, RunPlan::makeManualFourAxis(h1, h2, h3, h4, v, d)); }
bool RUNManager::startOffsetFourAxis(const double o, const double v, const int d) { return startCommon(this, RunPlan::makeOffsetFourAxis(o, v, d)); }

void RUNManager::stopFixedAxis()   { currentPlan_.reset(); daq_.release(DAQManager::Token::Run); ptz_.release(PTZManager::Token::Run); }
void RUNManager::stopManualFourAxis() { stopFixedAxis(); }
void RUNManager::stopOffsetFourAxis() { stopFixedAxis(); }

// ── PTZ 到达 → 等待 → 踢给 DAQ ──────────────────────────────
void RUNManager::onPTZArrived() {
    if (!currentPlan_) return;
    QTimer::singleShot(currentPlan_->durationSec * 1000, this, [this] {
        if (!currentPlan_) return;
        currentPlan_->current().daq.isLoop = false;
        currentPlan_->current().daq.saveData = true;
        daq_.start(DAQManager::Token::Run, currentPlan_);
    });
}

// ── DataProcessor 填充完毕 → 计数 → 下一轴 ────────────────
void RUNManager::onAxisDataReady(const std::shared_ptr<RunPlan> &plan) {
    if (!currentPlan_ || plan != currentPlan_) return;
    auto &ax = plan->current();
    if (ax.daq.dataReady()) {
        homWindPoints_.append({ax.ptz.actualLongitude, ax.ptz.actualLatitude, ax.daq.homWS, ax.daq.homCNR});
        cdlWindPoints_.append({ax.ptz.actualLongitude, ax.ptz.actualLatitude, ax.daq.cdlWS, ax.daq.cdlCNR});
    }
    if (plan->Count()) {
        tryCalculateWindProfile();
        plan->sessionTime = QDateTime::currentDateTime();
        plan->currentAxis = 0;
    }
    if (!plan->isComplete() && !ptz_.startRun(PTZManager::Token::Run, currentPlan_)) {
        appStatus_.showMessage("采集中止"); currentPlan_.reset(); daq_.release(DAQManager::Token::Run); ptz_.release(PTZManager::Token::Run);
    }
}

void RUNManager::tryCalculateWindProfile() {
    using namespace AppConfig::DataProcessConfig;
    if (homWindPoints_.size() < 4) { homWindPoints_.clear(); cdlWindPoints_.clear(); return; }
    auto homR = PLTStaticToolkit::CalcWindProfile(homWindPoints_, homDBinDist);
    auto cdlR = PLTStaticToolkit::CalcWindProfile(cdlWindPoints_, cdlDBinDist);
    homWindPoints_.clear(); cdlWindPoints_.clear();
    if (!currentPlan_) return;
    const QString stem = currentPlan_->fileStem();
    if (homR) emit windProfileReady(homR, stem + "_hom_wind");
    if (cdlR) emit windProfileReady(cdlR, stem + "_cdl_wind");
}
