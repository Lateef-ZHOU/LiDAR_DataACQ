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
//
// ============================================================
// "运行模块" = start + stop + 协程体 + 锁成员
// ============================================================
// 每个运行模式构成一个完整模块：
//   · start  函数：tryLockXXX → 存到本模块的锁成员 → 启协程
//   · stop   函数：用本模块的锁成员调 cancelXXX（鉴权天然通过）
//   · 协程体：     正常 / 中断两条出口都 releaseLockXXX → reset 锁成员
//   · 锁成员：     shared_ptr<XxxLock>，启动期间非空，结束/未启时为 null
//
// 跨模块 kill 的安全性：
//   · 模块 A 的 stop 只持模块 A 的锁成员；模块 B 的锁是另一个变量。
//   · A 的 stop 调 cancelXXX(A.lock.get())——B 的锁对 DM weak 不匹配，
//     无法影响 B 的运行。
//   · DM 不暴露 currentXXXLock，B 模块的锁不可能被 A 拿到——隔离落地为
//     编译期事实，不靠运行期检查。
//
// 中断信号路径：stop → cancelXXX(本模块锁) → DM 鉴权通过 → finishRun(null)
//   → task.cb 闪 null 给 Awaiter → 协程恢复 → 走 cleanup 分支 → release+reset。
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

    // ╔══ 模块一：单轴 / 多轴 RUN ════════════════════════════╗
    // 占 PTZ + DAQ 两把锁；两把锁存在 fixedAxisPTZ_ / fixedAxisDAQ_ 成员里。
    bool startFixedAxis(double hAngle, double vAngle, int durationSec)
    {
        if (!currentRun_.isReady())
        {
            appStatus_.showMessage("已有运行计划在执行，无法重复启动");
            return false;
        }
        fixedAxisPTZ_ = tryLockPTZ();
        if (!fixedAxisPTZ_)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            return false;
        }
        fixedAxisDAQ_ = tryLockDAQ();
        if (!fixedAxisDAQ_)
        {
            appStatus_.showMessage("DAQ 已被占用或未连接");
            fixedAxisPTZ_.reset();
            return false;
        }
        currentRun_ = runFixedAxisCoro(hAngle, vAngle, durationSec);
        return true;
    }

    // 停 RUN = 用本模块的两把锁分别 cancel。协程收到 null 后走 cleanup。
    void stopFixedAxis()
    {
        if (fixedAxisPTZ_)
            cancelPTZ(fixedAxisPTZ_.get());
        if (fixedAxisDAQ_)
            cancelDAQ(fixedAxisDAQ_.get());
    }

    // 多轴模式：等单轴 demo 验证通过后再实现
    bool startManualFourAxis(double, double, double, double, double, int) { return false; }
    void stopManualFourAxis() { stopFixedAxis(); }
    bool startOffsetFourAxis(double, double, int) { return false; }
    void stopOffsetFourAxis() { stopFixedAxis(); }

    // ╔══ 模块二：DAQ 设备测试（仅占 DAQ 锁）════════════════╗
    bool startDAQTest(int durationSec, bool save)
    {
        if (!currentDAQTest_.isReady())
        {
            appStatus_.showMessage("DAQ 测试正在运行");
            return false;
        }
        daqTestDAQ_ = tryLockDAQ();
        if (!daqTestDAQ_)
        {
            appStatus_.showMessage("DAQ 已被占用或未连接");
            return false;
        }
        currentDAQTest_ = runDAQTestCoro(durationSec, save);
        return true;
    }
    void stopDAQTest()
    {
        if (daqTestDAQ_)
            cancelDAQ(daqTestDAQ_.get());
    }

    // ╔══ 模块三：PTZ 设备测试（仅占 PTZ 锁）════════════════╗
    // 角度模式和方向模式共享一个 PTZ 测试槽位（同一时刻只能一种）。
    bool startPTZAngleTest(double hAngle, double vAngle)
    {
        if (!currentPTZTest_.isReady())
        {
            appStatus_.showMessage("PTZ 测试正在运行");
            return false;
        }
        ptzTestPTZ_ = tryLockPTZ();
        if (!ptzTestPTZ_)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            return false;
        }
        currentPTZTest_ = runPTZAngleTestCoro(hAngle, vAngle);
        return true;
    }

    bool startPTZDirecTest(PelcoD::Direction dir, int hSpeed, int vSpeed)
    {
        if (!currentPTZTest_.isReady())
        {
            appStatus_.showMessage("PTZ 测试正在运行");
            return false;
        }
        ptzTestPTZ_ = tryLockPTZ();
        if (!ptzTestPTZ_)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            return false;
        }
        currentPTZTest_ = runPTZDirecTestCoro(dir, hSpeed, vSpeed);
        return true;
    }

    void stopPTZ()
    {
        if (ptzTestPTZ_)
            cancelPTZ(ptzTestPTZ_.get());
    }

private:
    // ╔══ 协程任务体 ══════════════════════════════════════════╗
    //
    // 两个公共要点：
    //   ① 协程直接访问本模块的锁成员（this->fixedAxisPTZ_ 等）——锁的
    //      "宿主"是 RUNManager 成员，协程只是借用者。
    //   ② 唯一收尾就是 releaseLockXXX + 锁成员 reset——把锁还给 DM 同时
    //      也清空本模块的状态变量，下次 start 时能重新走 tryLock。

    // ── 单轴 RUN ────────────────────────────────────────────
    QCoro::Task<bool> runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
    {
        bool ok = true;

        appStatus_.showMessage("PTZ 转到位中...");
        std::shared_ptr<PTZTask> ptzPlan =
            std::make_shared<PTZAngleTask>(hAngle, vAngle);
        auto ptzResult = co_await TaskAwaiter<PTZTask>::make(*this, fixedAxisPTZ_, ptzPlan);
        if (!ptzResult)
        {
            appStatus_.showMessage("PTZ 任务失败 / 取消");
            ok = false;
        }
        else
        {
            appStatus_.showMessage(QString("DAQ 采集中 (%1 秒)...").arg(durationSec));
            std::shared_ptr<DAQTask> daqPlan = std::make_shared<DAQTask>(durationSec);
            auto daqResult = co_await TaskAwaiter<DAQTask>::make(*this, fixedAxisDAQ_, daqPlan);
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

        releaseLockDAQ(fixedAxisDAQ_);
        releaseLockPTZ(fixedAxisPTZ_);
        fixedAxisDAQ_.reset();
        fixedAxisPTZ_.reset();
        co_return ok;
    }

    // ── DAQ 设备测试 ────────────────────────────────────────
    QCoro::Task<bool> runDAQTestCoro(int durationSec, bool save)
    {
        appStatus_.showMessage(QString("DAQ 测试采集中 (%1 秒)%2...")
                                   .arg(durationSec)
                                   .arg(save ? "（落盘）" : "（不落盘）"));
        std::shared_ptr<DAQTask> plan = std::make_shared<DAQTask>(durationSec);
        auto result = co_await TaskAwaiter<DAQTask>::make(*this, daqTestDAQ_, plan);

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
        releaseLockDAQ(daqTestDAQ_);
        daqTestDAQ_.reset();
        co_return ok;
    }

    // ── PTZ 角度测试 ────────────────────────────────────────
    QCoro::Task<bool> runPTZAngleTestCoro(double hAngle, double vAngle)
    {
        appStatus_.showMessage(QString("PTZ 测试转向 (%1°, %2°)...")
                                   .arg(hAngle, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
        std::shared_ptr<PTZTask> plan =
            std::make_shared<PTZAngleTask>(hAngle, vAngle);
        auto result = co_await TaskAwaiter<PTZTask>::make(*this, ptzTestPTZ_, plan);

        const bool ok = static_cast<bool>(result);
        appStatus_.showMessage(ok ? "PTZ 角度测试到位" : "PTZ 角度测试失败 / 取消");
        releaseLockPTZ(ptzTestPTZ_);
        ptzTestPTZ_.reset();
        co_return ok;
    }

    // ── PTZ 方向测试 ────────────────────────────────────────
    // 方向运动靠"硬限位"自然终止；中途松开按键 → cancelPTZ → null。
    QCoro::Task<bool> runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
    {
        appStatus_.showMessage("PTZ 方向运动中...");
        std::shared_ptr<PTZTask> plan =
            std::make_shared<PTZDirecTask>(dir, hSpeed, vSpeed);
        auto result = co_await TaskAwaiter<PTZTask>::make(*this, ptzTestPTZ_, plan);

        const bool ok = static_cast<bool>(result);
        appStatus_.showMessage(ok ? "PTZ 到限位停止" : "PTZ 方向运动停止");
        releaseLockPTZ(ptzTestPTZ_);
        ptzTestPTZ_.reset();
        co_return ok;
    }

    // ── 把 DAQ 字节移交 DataProcessor 线程 ──────────────────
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

    // ── 各模块的协程槽 + 锁成员 ──────────────────────────
    // 锁的"宿主"在这一层：start 时存进来，coro 末尾 reset。模块隔离意味着
    // 每个 stop 函数只能 cancel 本模块的锁，跨模块 kill 自动失效。
    QCoro::Task<bool> currentRun_;
    std::shared_ptr<PTZLock> fixedAxisPTZ_;
    std::shared_ptr<DAQLock> fixedAxisDAQ_;

    QCoro::Task<bool> currentDAQTest_;
    std::shared_ptr<DAQLock> daqTestDAQ_;

    QCoro::Task<bool> currentPTZTest_;
    std::shared_ptr<PTZLock> ptzTestPTZ_;
};
