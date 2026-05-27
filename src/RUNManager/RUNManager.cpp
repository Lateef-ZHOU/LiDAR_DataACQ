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
    // TODO: 重新设计断联通知 — Handle 层的 connectionChanged 语义不同
    // connect(&ptz_, &SerialHandle::connectionChanged, this, &RUNManager::onDeviceDisconnected);
    // connect(&daq_, &PcapHandle::connectionChanged, this, &RUNManager::onDeviceDisconnected);
}

RUNManager::~RUNManager() = default;
void RUNManager::setDataSaver(DataSaver *saver) { dataSaver_ = saver; }

// ════════════════════════════════════════════════════════════
// startFixedAxis — 单轴 demo 入口
//
// 非协程；启动协程并把 Task 存进 currentRun_（必须持有）。
// 如果当前已有运行计划在执行，拒绝再次启动。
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
//   ① 申请 PTZ token，构造 PTZRunPlan（角度模式），启动
//   ② co_await PTZ 到位
//   ③ 释放 PTZ token
//   ④ 申请 DAQ token，构造 DAQRunPlan，启动
//   ⑤ co_await DAQ 数据齐
//   ⑥ 释放 DAQ token
//   ⑦ (TODO) 把 DAQ 结果交给 DataProcessor
//
// 当前 demo 不接 DataProcessor —— 仅验证 Token + 协程链路打通。
// ════════════════════════════════════════════════════════════
QCoro::Task<bool> RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
{
    // ── ① PTZ 阶段 ────────────────────────────────────
    auto ptzToken = PTZPlanToken::make();
    if (!ptz_.tryLock(ptzToken))
        co_return false;

    auto ptzPlan = std::make_unique<PTZRunPlan>(ptzToken, hAngle, vAngle);
    if (!ptz_.startRun(std::move(ptzPlan)))
    {
        (void)ptz_.release(ptzToken);
        co_return false;
    }

    appStatus_.showMessage("等待云台到位...");
    auto ptzResult = co_await ptzToken->awaitResult();
    (void)ptz_.release(ptzToken);

    if (!ptzResult)
    {
        appStatus_.showMessage("云台到位失败");
        co_return false;
    }

    // ── ② DAQ 阶段 ────────────────────────────────────
    auto daqToken = DAQPlanToken::make();
    if (!daq_.tryLock(daqToken))
        co_return false;

    auto daqPlan = std::make_unique<DAQRunPlan>(daqToken, true);
    daqPlan->sessionName = QStringLiteral("fixed");
    daqPlan->sessionTime = QDateTime::currentDateTime();
    daqPlan->durationSec = durationSec;
    if (!daq_.startRun(std::move(daqPlan)))
    {
        (void)daq_.release(daqToken);
        co_return false;
    }

    appStatus_.showMessage(QString("数采进行中 (%1 秒)...").arg(durationSec));
    auto daqResult = co_await daqToken->awaitResult();
    (void)daq_.release(daqToken);

    if (!daqResult || !daqResult->rawFrame)
    {
        appStatus_.showMessage("数采失败 — 未收到数据");
        co_return false;
    }

    appStatus_.showMessage(QString("数采完成 — rawFrame size = %1 bytes")
                                .arg(daqResult->rawFrame->size()));

    // TODO 下一步：把 daqResult 喂给 DataProcessor，
    //              processor 算完后走 windProfileReady → DataSaver
    co_return true;
}

// ── 停止 ────────────────────────────────────────────────
// TODO: 协程取消 + token 释放（需要把 token 提到成员、或用 QCoro 取消机制）
void RUNManager::stopFixedAxis() { /* TODO */ }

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
