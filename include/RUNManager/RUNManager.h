#pragma once
#include <QCoroTask>
#include "DeviceManager.h"
#include "PLTManager/DataProcessor.h"

// ============================================================
// RUNManager — 单/多轴采集流程编排（header-only）
//
// 继承 DeviceManager：所有设备访问 / 鉴权 / Lock 分发 / result 单播
// 都在那一层。这里只写"协程怎么编排 + 拿到 DAQ 字节后怎么投给 DataProcessor"。
//
// 上游：AppWindow 持有唯一实例
// 下游：
//   · DAQ 字节 → DataProcessor (queued invoke 到 worker thread)
//   · 多轴扫完  → 协程帧里攒的 4 点交给 DataProcessor 算风廓线（待实现）
//   · chart / 每帧存盘 由 DataProcessor 自己 emit 直达，RUNManager 不经手
//
// 协程范式（用 Lock + assignTask 自由函数）：
//   auto lock = tryLockPTZ();                          // shared_ptr<Lock>
//   if (!lock) co_return false;                        // 已被持有
//   auto r = co_await assignTask(lock, plan);          // Awaiter co-own lock
//   if (!r) co_return false;                           // startTask 失败 / 设备断开
//   // lock 出作用域 → ~Lock 调 stop_(user_) → DM 的 weak_ptr 自动 expire
// ============================================================
class RUNManager : public DeviceManager
{
    Q_OBJECT
public:
    explicit RUNManager(const AppStatusBar &statusBar, DataProcessor &processor,
                        QObject *parent = nullptr)
        : DeviceManager(statusBar, parent),
          processor_(processor), appStatus_(statusBar)
    {
    }

    ~RUNManager() override = default;

    // ── 单轴 demo 入口 ─────────────────────────────────────
    // 非协程；启动协程并把 Task 存进 currentRun_（必须持有，否则 frame 销毁）。
    // 已有运行计划在执行时拒绝再次启动。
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

    // stop：旧 Task 析构 → 协程帧析构 → 局部 Lock unique→shared_ptr 析构 →
    // ~Lock 调 dev.stopRun() 停设备状态机 → 一切清理。
    //
    // TODO（与 resume 层联动）：需要确认 QCoro::Task 在析构未完成的协程帧
    // 时会跑完所有局部 dtors（标准 C++20 行为是会的，QCoro 应该没问题）。
    // 否则需要回退到显式取消路径（再次走 deliverResult(nullptr)）。
    void stopFixedAxis()
    {
        currentRun_ = {};
    }

    // ── 多轴模式：等单轴 demo 验证通过后再实现（AppWindow UI 已挂） ──
    bool startManualFourAxis(double, double, double, double, double, int) { return false; }
    void stopManualFourAxis() { stopFixedAxis(); }
    bool startOffsetFourAxis(double, double, int) { return false; }
    void stopOffsetFourAxis() { stopFixedAxis(); }

private:
    // ── 协程任务体 ─────────────────────────────────────────
    // 走 Lock-based API：
    //   ① tryLockPTZ → co_await assignTask(lock, PTZAngleTask)
    //   ② tryLockDAQ → co_await assignTask(lock, DAQTask)
    //   ③ DAQ 字节 → ResultBase::takeBytes → invokeMethod 投到 processor_ 线程
    //   ④ 多轴时累 4 帧 → 末尾投给 processor_ 算风廓线（TODO）
    QCoro::Task<bool> runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
    {
        auto ptzLock = tryLockPTZ();
        if (!ptzLock)
        {
            appStatus_.showMessage("PTZ 已被占用");
            co_return false;
        }
        auto daqLock = tryLockDAQ();
        if (!daqLock)
        {
            appStatus_.showMessage("DAQ 已被占用");
            co_return false;
        }

        appStatus_.showMessage("PTZ 转到位中...");
        auto ptzPlan = std::make_shared<const PTZAngleTask>(hAngle, vAngle);
        auto ptzResult = co_await assignTask(ptzLock, ptzPlan);
        if (!ptzResult)
        {
            appStatus_.showMessage("PTZ 任务失败 / 取消");
            co_return false;
        }

        appStatus_.showMessage(QString("DAQ 采集中 (%1 秒)...").arg(durationSec));
        auto daqPlan = std::make_shared<const DAQTask>(durationSec);
        auto daqResult = co_await assignTask(daqLock, daqPlan);
        if (!daqResult)
        {
            appStatus_.showMessage("DAQ 任务失败 / 取消");
            co_return false;
        }

        // DAQ 字节 → DataProcessor（queued 到它自己的 QThread）
        auto frame = std::make_shared<const QByteArray>(
            ResultBase::takeBytes(std::move(daqResult)));
        QMetaObject::invokeMethod(&processor_,
                                  &DataProcessor::processFrame,
                                  Qt::QueuedConnection, frame);

        appStatus_.showMessage("单轴完成");
        co_return true;
        // ptzLock / daqLock 出作用域 → 自动 stopRun + 归还锁
    }

    DataProcessor &processor_;
    const AppStatusBar &appStatus_;
    QCoro::Task<bool> currentRun_;  // 必须持有，否则协程立即销毁
};
