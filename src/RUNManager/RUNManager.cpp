#include "RUNManager.h"
#include <QCoroSignal>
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
    // TODO: Handle 层的 connectionChanged 语义不同，需重新设计断联通知
    // connect(&ptz_, &SerialHandle::connectionChanged, this, &RUNManager::onDeviceDisconnected);
    // connect(&daq_, &PcapHandle::connectionChanged, this, &RUNManager::onDeviceDisconnected);
}

RUNManager::~RUNManager() = default;
void RUNManager::setDataSaver(DataSaver *saver) { dataSaver_ = saver; }

// ════════════════════════════════════════════════════════════
// startFixedAxis — 单轴 demo 入口
//
// 非协程；启动协程并把 Task 存进 currentRun_（必须持有）。
// 当前已有运行计划在执行时拒绝再次启动。
// ════════════════════════════════════════════════════════════
bool RUNManager::startFixedAxis(double hAngle, double vAngle, int durationSec)
{
    if (!currentRun_.isReady())
    {
        appStatus_.showMessage("已有运行计划在执行，无法重复启动");
        return false;
    }
    currentRun_ = runFixedAxisCoro(hAngle, vAngle, durationSec);
    return true;
}

// ════════════════════════════════════════════════════════════
// runFixedAxisCoro — 单轴流程协程体
//
// 步骤：
//   ① 起 PTZTask，startRun
//   ② co_await ptz_::resultReady（直接听 device 的 Qt 信号）
//   ③ 起 DAQTask，startRun
//   ④ co_await daq_::resultReady
//   ⑤ (TODO 下一步) 把 daqResult 喂给 DataProcessor
//
// 当前 demo 仅验证 atomic-feedFn 状态机 + qCoro 信号链路。
// ════════════════════════════════════════════════════════════
QCoro::Task<bool> RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
{
    // ── ① PTZ 阶段 ────────────────────────────────────
    auto ptzPlan = std::make_shared<const PTZTask>(PTZTask::angle(hAngle, vAngle));
    if (!ptz_.startRun(ptzPlan))
        co_return false;

    appStatus_.showMessage("等待云台到位...");
    PTZResult *rawPtz = co_await qCoro(&ptz_, &SerialDevice::resultReady);
    auto ptzResult = std::unique_ptr<PTZResult>(rawPtz);
    if (!ptzResult || !ptzResult->isComplete())
    {
        appStatus_.showMessage("云台到位失败");
        co_return false;
    }

    // ── ② DAQ 阶段 ────────────────────────────────────
    DAQTask daqPlanRaw;
    daqPlanRaw.durationSec = durationSec;
    auto daqPlan = std::make_shared<const DAQTask>(std::move(daqPlanRaw));
    if (!daq_.startRun(daqPlan))
        co_return false;

    appStatus_.showMessage(QString("数采进行中 (%1 秒)...").arg(durationSec));
    DAQResult *rawDaq = co_await qCoro(&daq_, &PcapDevice::resultReady);
    auto daqResult = std::unique_ptr<DAQResult>(rawDaq);
    if (!daqResult || daqResult->rawFrame().isEmpty())
    {
        appStatus_.showMessage("数采失败 — 未收到数据");
        co_return false;
    }

    appStatus_.showMessage(QString("数采完成 — rawFrame size = %1 bytes")
                                .arg(daqResult->rawFrame().size()));

    // TODO 下一步：把 daqResult 杀鸡取卵交给 DataProcessor
    //   auto bytes = DAQResult::takeRawFrame(std::move(daqResult));
    //   bundle->rawFrame = std::make_shared<const QByteArray>(std::move(bytes));
    //   processor 算完后走 windProfileReady → DataSaver
    co_return true;
}

// ── 停止 ────────────────────────────────────────────────
// TODO: 协程取消 + Device.stopRun
void RUNManager::stopFixedAxis()
{
    ptz_.stopRun();
    daq_.stopRun();
}

// ── 多轴模式：等单轴 demo 验证通过后再实现 ──
bool RUNManager::startManualFourAxis(double, double, double, double, double, int) { return false; }
void RUNManager::stopManualFourAxis() { stopFixedAxis(); }
bool RUNManager::startOffsetFourAxis(double, double, int) { return false; }
void RUNManager::stopOffsetFourAxis() { stopFixedAxis(); }

// ── 设备断开 → 清空状态 ──────────────────────────────────
void RUNManager::onDeviceDisconnected()
{
    homWindPoints_.clear();
    cdlWindPoints_.clear();
}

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
