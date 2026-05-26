#include "RUNManager.h"
#include <QTimer>
#include "AppConfig.h"
#include "Widgets/AppStatusBar.h"
#include "Device/DeviceBase.h"
#include "PLTManager/DataProcessor.h"
#include "PLTManager/DataSaver.h"

RUNManager::RUNManager(PcapDevice &daq, SerialDevice &ptz, DataProcessor &processor,
                       const AppStatusBar &appStatus, QObject *parent)
    : QObject(parent), daq_(daq), ptz_(ptz), processor_(processor), appStatus_(appStatus)
{
    // TODO: 信号体系重构 — 直接连接 token->resultReady 获取结果
    // connect(&ptz_, &DeviceBaseSignal::receiveComplete, this, &RUNManager::onPTZArrived);
    // connect(&processor_, &DataProcessor::axisDataReady, this, &RUNManager::onAxisDataReady);
    // TODO: Handle 层的 connectionChanged 语义不同，需重新设计断联通知
    // connect(&ptz_, &PTZDevice::connectionError, this, &RUNManager::onDeviceDisconnected);
    // connect(&daq_, &DAQDevice::connectionError, this, &RUNManager::onDeviceDisconnected);
}

RUNManager::~RUNManager() = default;
void RUNManager::setDataSaver(DataSaver *saver) { dataSaver_ = saver; }

// ── 启动 / 停止（test 方法暂由 RUNManager 直接构造 plan，后续重写）──
bool RUNManager::startFixedAxis(double, double, int) { return false; }
void RUNManager::stopFixedAxis() { /* TODO: currentToken_.reset(); */ }
bool RUNManager::startManualFourAxis(double, double, double, double, double, int) { return false; }
void RUNManager::stopManualFourAxis() { stopFixedAxis(); }
bool RUNManager::startOffsetFourAxis(double, double, int) { return false; }
void RUNManager::stopOffsetFourAxis() { stopFixedAxis(); }

// ── 设备断开 → 清空状态 ──────────────────────────────────
void RUNManager::onDeviceDisconnected()
{
    /* TODO: currentToken_.reset(); */
    homWindPoints_.clear();
    cdlWindPoints_.clear();
}

// ── PTZ 到达 → 等待 → 踢给 DAQ ──────────────────────────────
/* TODO: 信号体系重构
void RUNManager::onPTZArrived(PTZResult result)
{
    Q_UNUSED(result);
}

// ── DataProcessor 填充完毕 → 计数 → 下一轴 ────────────────
void RUNManager::onAxisDataReady(DAQResult result)
{
    if (result.dataReady())
    {
        homWindPoints_.append({*result.actualLongitude, *result.actualLatitude, result.homWS, result.homCNR});
        cdlWindPoints_.append({*result.actualLongitude, *result.actualLatitude, result.cdlWS, result.cdlCNR});
        tryCalculateWindProfile(result.fileStem());
    }
}
*/

void RUNManager::tryCalculateWindProfile(const QString &fileStem)
{
    using namespace AppConfig::DataProcessConfig;
    if (homWindPoints_.size() < 4)
    {
        homWindPoints_.clear();
        cdlWindPoints_.clear();
        return;
    }
    auto homR = PLTStaticToolkit::CalcWindProfile(homWindPoints_, homDBinDist);
    auto cdlR = PLTStaticToolkit::CalcWindProfile(cdlWindPoints_, cdlDBinDist);
    homWindPoints_.clear();
    cdlWindPoints_.clear();
    if (homR)
        emit windProfileReady(homR, fileStem + "_hom_wind");
    if (cdlR)
        emit windProfileReady(cdlR, fileStem + "_cdl_wind");
}
