#pragma once
#include <QObject>
#include <QCoroTask>
#include "AppConfig.h"
#include "Device/Task.h"
#include "Device/DeviceBase.h"
#include "PLTManager/DataProcessor.h"
#include "PLTManager/DataSaver.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// RUNManager — 单/多轴采集流程编排（header-only）
//
// 协程模式下方法体都很短（startRun → suspend → 结果回流 → 继续），
// 拆 .cpp 收益不大，header-only 便于 inline 和阅读。
//
// 上游：AppWindow 持有唯一实例
// 下游：
//   · DAQ 字节 → DataProcessor (queued invoke 到 worker thread)
//   · 风廓线   → DataSaver (signal windProfileReady)
//   · chart / 每帧存盘 由 DataProcessor 自己 emit 直达，RUNManager 不经手
// ============================================================
class RUNManager : public QObject
{
    Q_OBJECT
public:
    explicit RUNManager(PcapDevice &daq, SerialDevice &ptz, DataProcessor &processor,
                        const AppStatusBar &appStatus, QObject *parent = nullptr)
        : QObject(parent), daq_(daq), ptz_(ptz), processor_(processor), appStatus_(appStatus)
    {
        // 两路设备的连接变更信号——Device 派生类用"虚信号"override
        // HandleBase 链路；这里 connect 到本地槽。AutoConnection 同主线程，
        // 实际是 DirectConnection。
        connect(&ptz_, &SerialDevice::connectionChanged,
                this, &RUNManager::onDeviceConnChange);
        connect(&daq_, &PcapDevice::connectionChanged,
                this, &RUNManager::onDeviceConnChange);
    }

    ~RUNManager() override = default;

    // ── 单轴 demo 入口 ─────────────────────────────────────
    // 非协程；启动协程并把 Task 存进 currentRun_（必须持有，否则 frame 销毁）。
    // 已有运行计划在执行时拒绝再次启动。
    //
    // TODO（与 resume 层联动）：当前 runFixedAxisCoro 没有 co_await，
    // 进去就 co_return false → Task 始终 isReady → 这道 isReady 闸永远
    // 挡不住第二次调用。等 resume 层就位、协程真的会挂起时这道闸才生效。
    bool startFixedAxis(double hAngle, double vAngle, int durationSec)
    {
        if (!currentRun_.isReady())
        {
            appStatus_.showMessage("已有运行计划在执行，无法重复启动");
            return false;
        }
        currentRun_ = runFixedAxisCoro(hAngle, vAngle, durationSec);
        return true;
    }

    // TODO（与 resume 层联动）：协程取消必须跟 onPTZResult / onDAQResult 的
    // resume 同源——挂起在 PendingAwaiter 上的协程，正常路径写 result +
    // h.resume()，stop 路径写 canceled=true + h.resume()，协程 await_resume
    // 取到 nullptr 即 co_return false 自行收尾。此处仅停 Device 不唤醒挂起
    // 的协程会导致 frame 泄漏 + currentRun_ 永远 not-ready。
    //
    // 现状"对"是因为协程根本没挂起，进去就 ready；不是设计正确。
    void stopFixedAxis()
    {
        ptz_.stopRun();
        daq_.stopRun();
    }

    // ── 多轴模式：等单轴 demo 验证通过后再实现 ──
    // bool startManualFourAxis(double, double, double, double, double, int) { return false; }
    // void stopManualFourAxis() { stopFixedAxis(); }
    // bool startOffsetFourAxis(double, double, int) { return false; }
    // void stopOffsetFourAxis() { stopFixedAxis(); }

    // ── Device 上抛回调（static + user 指针，pcap_loop 风格）────
    // Device 在构造时注入 (static fn, this) 二元组，运行时通过 user 拿回
    // RUNManager 实例。AppWindow 成员初始化顺序里 Device 先于 RUNManager，
    // 但 &runManager_ 在 brace init 求值时只是个地址表达式，回调实际触发
    // 已在 AppWindow ctor 结束之后，那时 runManager_ 早已就位。
    //
    // onDAQResult：取字节 → QueuedConnection 投到 DataProcessor 自己的线程。
    //   · DataProcessor 是 QThread 子类，自己跑事件循环，processFrame 在其
    //     线程里执行；算完之后 emit 给 chart（自动 queued 回主线程，Qt 规定）
    //     + emit axisDataReady 给 DataSaver（DataSaver 自己订阅）。
    //   · RUNManager 全程不直接经手 chart / DataSaver，只是 DAQ→Processor
    //     这一条桥。
    // onPTZResult：stub，等鉴权/路由层把 result resume 给当前协程。
    static void onPTZResult(void *user, std::unique_ptr<PTZResult> result)
    {
        auto *self = static_cast<RUNManager *>(user);
        if (!self)
            return;
        // TODO: 路由到当前协程的 resume 点
        Q_UNUSED(result);
    }

    static void onDAQResult(void *user, std::unique_ptr<DAQResult> result)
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

signals:
    void windProfileReady(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
                          const QString &fileStem);

private slots:
    // 任一 Device 的 connectionChanged 信号 → 这里（ctor 内 connect 两路）。
    // disconnect 时清聚合状态 + 取消协程（取消是 TODO）；connect 暂无动作。
    // PTZ / DAQ 不区分（两路都接到这），需要差异化再拆两个槽。
    void onDeviceConnChange(bool connected)
    {
        if (connected)
            return;
        // TODO: 取消正在飞的协程（currentRun_），目前协程也没真正跑起来
        homWindPoints_.clear();
        cdlWindPoints_.clear();
    }

private:
    void tryCalculateWindProfile(const QString &fileStem)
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

    // ── 协程任务体 ─────────────────────────────────────
    // 旧版（已废）：co_await ptz_::resultReady 直接监听 Qt 信号。
    // 新版：Device 端去掉了 resultReady 信号，改用 onPTZResult / onDAQResult
    //      静态回调上抛 unique_ptr<Result>。这里的协程体需要：
    //        ① 注册"等待 PTZ 完成"的 resume 点 → suspend
    //        ② onPTZResult 触发 → 写入结果 + resume 协程
    //        ③ 同理 DAQ
    //      路由 / resume 机制由 RUNManager 鉴权系统接管，待实现。
    //
    // 当前是占位实现：startRun 后直接 co_return false，保证编译通过。
    QCoro::Task<bool> runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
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

    PcapDevice &daq_;
    SerialDevice &ptz_;
    DataProcessor &processor_;
    const AppStatusBar &appStatus_;
    QCoro::Task<bool> currentRun_;  // 必须持有，否则协程立即销毁
    QList<PLTStaticToolkit::WindProfileInput> homWindPoints_, cdlWindPoints_;
};
