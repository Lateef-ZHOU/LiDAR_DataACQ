#include "RUNManager.h"
#include <QTimer>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "DAQ/DAQDevice.h"
#include "PLTManager/DataProcessor.h"
#include "PLTManager/DataSaver.h"
#include "PTZ/PTZDevice.h"

RUNManager::RUNManager(DAQDevice &daq, PTZDevice &ptz, DataProcessor &processor,
                       const AppStatusBar &appStatus, QObject *parent)
    : QObject(parent), daq_(daq), ptz_(ptz), processor_(processor), appStatus_(appStatus) {
    connect(&ptz_, &PTZDevice::angleReached, this, &RUNManager::onPTZArrived);
    connect(&processor_, &DataProcessor::axisDataReady, this, &RUNManager::onAxisDataReady);
    connect(&ptz_, &PTZDevice::connectionError, this, &RUNManager::onDeviceDisconnected);
    connect(&daq_, &DAQDevice::connectionError, this, &RUNManager::onDeviceDisconnected);
}

RUNManager::~RUNManager() = default;
void RUNManager::setDataSaver(DataSaver *saver) { dataSaver_ = saver; }

// ── 启动 / 停止（test 方法暂由 RUNManager 直接构造 plan，后续重写）──
bool RUNManager::startFixedAxis(double, double, int) { return false; }
void RUNManager::stopFixedAxis() { currentToken_.reset(); }
bool RUNManager::startManualFourAxis(double, double, double, double, double, int) { return false; }
void RUNManager::stopManualFourAxis() { stopFixedAxis(); }
bool RUNManager::startOffsetFourAxis(double, double, int) { return false; }
void RUNManager::stopOffsetFourAxis() { stopFixedAxis(); }

// ── 设备断开 → 清空状态 ──────────────────────────────────
void RUNManager::onDeviceDisconnected() {
    currentToken_.reset();
    homWindPoints_.clear();
    cdlWindPoints_.clear();
}

// ── PTZ 到达 → 等待 → 踢给 DAQ ──────────────────────────────
void RUNManager::onPTZArrived(PTZResult result) {
    Q_UNUSED(result);
    // TODO: 从 PTZResult 提取实际角度，构造 DAQRunPlan，调用 daq_.startReceive()
}

// ── DataProcessor 填充完毕 → 计数 → 下一轴 ────────────────
void RUNManager::onAxisDataReady(DAQResult result) {
    if (result.dataReady()) {
        homWindPoints_.append({*result.actualLongitude, *result.actualLatitude, result.homWS, result.homCNR});
        cdlWindPoints_.append({*result.actualLongitude, *result.actualLatitude, result.cdlWS, result.cdlCNR});
        tryCalculateWindProfile(result.fileStem());
    }
    // TODO: 轴计数 + 下一轴 ptz_.startRun()
}

void RUNManager::tryCalculateWindProfile(const QString &fileStem) {
    using namespace AppConfig::DataProcessConfig;
    if (homWindPoints_.size() < 4) { homWindPoints_.clear(); cdlWindPoints_.clear(); return; }
    auto homR = PLTStaticToolkit::CalcWindProfile(homWindPoints_, homDBinDist);
    auto cdlR = PLTStaticToolkit::CalcWindProfile(cdlWindPoints_, cdlDBinDist);
    homWindPoints_.clear(); cdlWindPoints_.clear();
    if (homR) emit windProfileReady(homR, fileStem + "_hom_wind");
    if (cdlR) emit windProfileReady(cdlR, fileStem + "_cdl_wind");
}
