#pragma once
#include <QCoroTask>
#include "DeviceManager.h"
#include "PLTManager/DataProcessor.h"

// ============================================================
// RUNManager — 单/多轴采集 + 设备独立测试 的协程编排（header-only）
//
// 继承 DeviceManager：所有设备访问 / 鉴权 / Lock 分发都在那一层。
// 这里只写"协程怎么编排 + 拿到 DAQ 字节后怎么投给 DataProcessor"。
//
// 锁的占用模式：
//   · 单轴 / 多轴 RUN  —— 同时占 PTZ + DAQ 锁
//   · PTZ 设备测试     —— 仅占 PTZ 锁（角度模式 / 方向模式）
//   · DAQ 设备测试     —— 仅占 DAQ 锁
//   所有路径走同一套 tryLockXXX，因此 "测试运行中→单轴 Start" 自动拒绝。
//
// ============================================================
// 协程"管杀管埋"范式
// ============================================================
//   开启协程 → tryLockXXX 拿锁 → 执行指令 → 等结果
//     情况 1（正常完成）：拿到 result   → releaseLockXXX → 退出协程
//     情况 2（外部中断）：拿到 nullptr → releaseLockXXX → 退出协程
//
// 两条路径出口一致：唯一动作就是 releaseLockXXX。
// 设备的"停止指令"封装在设备层 finishRun 里（通过 PlanT::buildStopCommand）。
//
// 锁的生命完全闭包在协程内：start 和 stop 不共享锁。stopXXX 通过
// currentXXXLock() 取 DM 自己认可的那把锁，再传给 cancelXXX 走鉴权。
// stopXXX 调完即返，不等待协程跑完。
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

    // ╔══ 单轴 / 多轴 RUN ════════════════════════════════════╗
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

    // 停 RUN = 给两条锁同时投 null。协程自己负责发 PTZ Stop 帧 + 释放两把锁。
    // cancelXXX 现在要求传 Lock* 鉴权；通过 currentXXXLock() 取 DM 自己认可
    // 的那把，传给 cancelXXX。currentLock 取空说明没在跑，no-op。
    void stopFixedAxis()
    {
        if (auto p = currentPTZLock())
            cancelPTZ(p.get());
        if (auto p = currentDAQLock())
            cancelDAQ(p.get());
    }

    // 多轴模式：等单轴 demo 验证通过后再实现
    bool startManualFourAxis(double, double, double, double, double, int) { return false; }
    void stopManualFourAxis() { stopFixedAxis(); }
    bool startOffsetFourAxis(double, double, int) { return false; }
    void stopOffsetFourAxis() { stopFixedAxis(); }

    // ╔══ DAQ 设备测试（仅占 DAQ 锁）═════════════════════════╗
    // save = UI 的 daqTestSave 复选框值；processFrame 据此决定是否落盘。
    bool startDAQTest(int durationSec, bool save)
    {
        if (!currentDAQTest_.isReady())
        {
            appStatus_.showMessage("DAQ 测试正在运行");
            return false;
        }
        currentDAQTest_ = runDAQTestCoro(durationSec, save);
        return true;
    }
    void stopDAQTest()
    {
        if (auto p = currentDAQLock())
            cancelDAQ(p.get());
    }

    // ╔══ PTZ 设备测试（仅占 PTZ 锁）═════════════════════════╗
    // 角度模式：定位到 (h, v)；进行中按 Start 再次启动会被拒绝。
    bool startPTZAngleTest(double hAngle, double vAngle)
    {
        if (!currentPTZTest_.isReady())
        {
            appStatus_.showMessage("PTZ 测试正在运行");
            return false;
        }
        currentPTZTest_ = runPTZAngleTestCoro(hAngle, vAngle);
        return true;
    }

    // 方向模式：进行中按 Start 同样拒绝（按 Stop 等收尾再启新方向）。
    // 与角度模式同槽位（currentPTZTest_）。
    bool startPTZDirecTest(PelcoD::Direction dir, int hSpeed, int vSpeed)
    {
        if (!currentPTZTest_.isReady())
        {
            appStatus_.showMessage("PTZ 测试正在运行");
            return false;
        }
        currentPTZTest_ = runPTZDirecTestCoro(dir, hSpeed, vSpeed);
        return true;
    }

    // 统一 PTZ Stop：给 PTZ 投 null，协程自己发 Stop 帧 + 释放锁。
    // 空闲时 currentPTZLock 返 nullptr → 整体 no-op。
    void stopPTZ()
    {
        if (auto p = currentPTZLock())
            cancelPTZ(p.get());
    }

private:
    // ╔══ 协程任务体 ══════════════════════════════════════════╗
    //
    // 两个公共要点：
    //   ① shared_ptr<PTZTask> / <DAQTask> 显式声基类型——避免 TaskAwaiter
    //      模板在 (DeviceLock<PTZTask>, PTZAngleTask) 这对参数上推不出 TaskT；
    //   ② 唯一收尾就是 releaseLockXXX——正常 / 中断共用同一条出口。
    //      "硬件停止指令"封装在设备层 finishRun 里，协程不关心字节细节。
    //   ③ TaskAwaiter<T>::make(*this, lock, task) 构造 awaiter——DM 在
    //      Awaiter 下层不该认识 Awaiter；工厂方法挂在 Awaiter 自己身上，
    //      调用方传 dm 引用进来。

    // ── 单轴 RUN ────────────────────────────────────────────
    QCoro::Task<bool> runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
    {
        auto ptzLock = tryLockPTZ();
        if (!ptzLock)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            co_return false;
        }
        auto daqLock = tryLockDAQ();
        if (!daqLock)
        {
            appStatus_.showMessage("DAQ 已被占用或未连接");
            releaseLockPTZ(ptzLock);
            co_return false;
        }

        bool ok = true;

        appStatus_.showMessage("PTZ 转到位中...");
        std::shared_ptr<PTZTask> ptzPlan =
            std::make_shared<PTZAngleTask>(hAngle, vAngle);
        auto ptzResult = co_await TaskAwaiter<PTZTask>::make(*this, ptzLock, ptzPlan);
        if (!ptzResult)
        {
            appStatus_.showMessage("PTZ 任务失败 / 取消");
            ok = false;
        }
        else
        {
            appStatus_.showMessage(QString("DAQ 采集中 (%1 秒)...").arg(durationSec));
            std::shared_ptr<DAQTask> daqPlan = std::make_shared<DAQTask>(durationSec);
            auto daqResult = co_await TaskAwaiter<DAQTask>::make(*this, daqLock, daqPlan);
            if (!daqResult)
            {
                appStatus_.showMessage("DAQ 任务失败 / 取消");
                ok = false;
            }
            else
            {
                dispatchFrame(std::move(daqResult), /*save=*/true);
                appStatus_.showMessage("单轴完成");
            }
        }

        releaseLockDAQ(daqLock);
        releaseLockPTZ(ptzLock);
        co_return ok;
    }

    // ── DAQ 设备测试 ────────────────────────────────────────
    QCoro::Task<bool> runDAQTestCoro(int durationSec, bool save)
    {
        auto lock = tryLockDAQ();
        if (!lock)
        {
            appStatus_.showMessage("DAQ 已被占用或未连接");
            co_return false;
        }

        appStatus_.showMessage(QString("DAQ 测试采集中 (%1 秒)%2...")
                                   .arg(durationSec)
                                   .arg(save ? "（落盘）" : "（不落盘）"));
        std::shared_ptr<DAQTask> plan = std::make_shared<DAQTask>(durationSec);
        auto result = co_await TaskAwaiter<DAQTask>::make(*this, lock, plan);

        const bool ok = static_cast<bool>(result);
        if (ok)
        {
            dispatchFrame(std::move(result), save);
            appStatus_.showMessage("DAQ 测试完成");
        }
        else
        {
            appStatus_.showMessage("DAQ 测试失败 / 取消");
        }
        releaseLockDAQ(lock);
        co_return ok;
    }

    // ── PTZ 角度测试 ────────────────────────────────────────
    QCoro::Task<bool> runPTZAngleTestCoro(double hAngle, double vAngle)
    {
        auto lock = tryLockPTZ();
        if (!lock)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            co_return false;
        }

        appStatus_.showMessage(QString("PTZ 测试转向 (%1°, %2°)...")
                                   .arg(hAngle, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
        std::shared_ptr<PTZTask> plan =
            std::make_shared<PTZAngleTask>(hAngle, vAngle);
        auto result = co_await TaskAwaiter<PTZTask>::make(*this, lock, plan);

        const bool ok = static_cast<bool>(result);
        appStatus_.showMessage(ok ? "PTZ 角度测试到位" : "PTZ 角度测试失败 / 取消");
        releaseLockPTZ(lock);
        co_return ok;
    }

    // ── PTZ 方向测试 ────────────────────────────────────────
    // 方向运动靠"硬限位"自然终止；中途松开按键 → cancelPTZ → null。
    // 两条路径都走 releaseLockPTZ：物理停帧由 ptz_.finishRun() 内部发。
    QCoro::Task<bool> runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
    {
        auto lock = tryLockPTZ();
        if (!lock)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            co_return false;
        }

        appStatus_.showMessage("PTZ 方向运动中...");
        std::shared_ptr<PTZTask> plan =
            std::make_shared<PTZDirecTask>(dir, hSpeed, vSpeed);
        auto result = co_await TaskAwaiter<PTZTask>::make(*this, lock, plan);

        const bool ok = static_cast<bool>(result);
        appStatus_.showMessage(ok ? "PTZ 到限位停止" : "PTZ 方向运动停止");
        releaseLockPTZ(lock);
        co_return ok;
    }

    // ── 把 DAQ 字节移交 DataProcessor 线程 ──────────────────
    // 用 lambda 形式的 invokeMethod：Qt6 支持，参数 (frame, save) 不用注册
    // 元类型。frame 用 shared_ptr 包一份字节，跨线程零拷贝。
    template <typename Result>
    void dispatchFrame(std::unique_ptr<Result> result, bool save)
    {
        auto frame = std::make_shared<const QByteArray>(
            ResultBase::takeBytes(std::move(result)));
        QMetaObject::invokeMethod(&processor_,
                                  [this, frame, save]
                                  { processor_.processFrame(frame, save); },
                                  Qt::QueuedConnection);
    }

    DataProcessor &processor_;
    const AppStatusBar &appStatus_;

    // 三个协程槽：RUN / DAQ Test / PTZ Test 各持一条。
    // RUN 与设备测试通过 tryLockXXX 自然互斥；同类型测试之间也是。
    QCoro::Task<bool> currentRun_;
    QCoro::Task<bool> currentDAQTest_;
    QCoro::Task<bool> currentPTZTest_;
};
