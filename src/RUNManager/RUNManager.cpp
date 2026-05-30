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
    // TODO: Handle 层的 connectionChanged 语义不同，需重新设计断联通知
    // connect(&ptz_, &SerialHandle::connectionChanged, this, &RUNManager::onDeviceDisconnected);
    // connect(&daq_, &PcapHandle::connectionChanged, this, &RUNManager::onDeviceDisconnected);
}

RUNManager::~RUNManager() = default;

// ════════════════════════════════════════════════════════════
// Device 上抛回调（static + user 指针，pcap_loop 风格）
//
// onDAQResult：取字节 → QueuedConnection 投到 DataProcessor 自己的线程。
//   · DataProcessor 是 QThread 子类，自己跑事件循环，processFrame 在其线程
//     里执行；算完之后 emit 给 chart（自动 queued 回主线程，Qt 规定）+
//     emit axisDataReady 给 DataSaver（DataSaver 自己订阅）。
//   · RUNManager 全程不直接经手 chart / DataSaver，只是这条 DAQ→Processor
//     的桥。
// onPTZResult：仍是 stub，等鉴权/路由层把 result resume 给当前协程。
// ════════════════════════════════════════════════════════════
void RUNManager::onPTZResult(void *user, std::unique_ptr<PTZResult> result)
{
    auto *self = static_cast<RUNManager *>(user);
    if (!self)
        return;
    // TODO: 路由到当前协程的 resume 点
    Q_UNUSED(result);
}

void RUNManager::onDAQResult(void *user, std::unique_ptr<DAQResult> result)
{
    auto *self = static_cast<RUNManager *>(user);
    if (!self || !result)
        return;
    auto frame = std::make_shared<const QByteArray>(
        ResultBase::takeBytes(std::move(result)));
    QMetaObject::invokeMethod(&self->processor_,
                              &DataProcessor::processFrame,
                              Qt::QueuedConnection, frame);
}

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
// 旧版（已废）：co_await ptz_::resultReady 直接监听 Qt 信号。
// 新版：Device 端去掉了 resultReady 信号，改用 RUNManager::onPTZResult /
//      onDAQResult 静态回调上抛 unique_ptr<Result>。这里的协程体需要：
//        ① 注册"等待 PTZ 完成"的 resume 点 → suspend
//        ② onPTZResult 触发 → 写入结果 + resume 协程
//        ③ 同理 DAQ
//      路由 / resume 机制由 RUNManager 鉴权系统接管，待实现。
//
// 当前是占位实现：startRun 后直接 co_return false，保证编译通过。
// ════════════════════════════════════════════════════════════
QCoro::Task<bool> RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
{
    Q_UNUSED(durationSec);

    std::shared_ptr<const PTZTask> ptzPlan = std::make_shared<const PTZAngleTask>(hAngle, vAngle);
    if (!ptz_.startRun(ptzPlan))
        co_return false;

    appStatus_.showMessage("等待云台到位... (TODO: resume on RUNManager::onPTZResult)");

    // TODO: 等鉴权 / 路由系统就位后，恢复完整流程：
    //   ① PTZ 完成 → 启 DAQ
    //   ② DAQ 完成 → ResultBase::takeBytes 喂 DataProcessor
    //   ③ processor 算完 → windProfileReady → DataSaver
    co_return false;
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
