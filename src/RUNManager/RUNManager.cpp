#include "RUNManager.h"

// ============================================================
// RUNManager 协程体——4 个 runXxxCoro 的状态机逻辑
//
// 协程三段式（acquire → work → release）：
//   ① 拿锁 + 失败提示 + 早退（acquire）
//   ② 任务编排 + 等结果（work）
//   ③ 释放锁 + reset 成员（release）
//
// 这套对称之所以好：start 函数只判"协程槽是否空闲"，acquire/release 责任
// 全在协程内；start 失败的提示（PTZ/DAQ 占用 / 未连接）也由协程统一报。
// ============================================================

// ============================================================
// 模块一：单轴 RUN
// ============================================================
// PTZ + DAQ 两把锁先后拿；中途若 DAQ 拿不到，先归还 PTZ 再退。
QCoro::Task<bool> RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
{
    const QDateTime sessionStart = QDateTime::currentDateTime();

    // ── acquire ──
    fixedAxisPTZ_ = tryLockPTZ();
    if (!fixedAxisPTZ_)
    {
        appStatus_.showMessage("PTZ 已被占用或未连接");
        co_return false;
    }
    fixedAxisDAQ_ = tryLockDAQ();
    if (!fixedAxisDAQ_)
    {
        appStatus_.showMessage("DAQ 已被占用或未连接");
        releaseLockPTZ(fixedAxisPTZ_);
        fixedAxisPTZ_.reset();
        co_return false;
    }

    // ── work ──
    bool ok = true;

    appStatus_.showMessage("PTZ 转到位中...");
    std::shared_ptr<PTZTask> ptzPlan =
        std::make_shared<PTZAngleTask>(hAngle, vAngle);
    auto ptzResult = co_await TaskAwaiter<PTZTask>(*this, fixedAxisPTZ_, ptzPlan);
    if (!ptzResult)
    {
        appStatus_.showMessage("PTZ 任务失败 / 取消");
        ok = false;
    }
    else
    {
        appStatus_.showMessage(QString("DAQ 采集中 (%1 秒)...").arg(durationSec));
        std::shared_ptr<DAQTask> daqPlan = std::make_shared<DAQTask>(durationSec);
        auto daqResult = co_await TaskAwaiter<DAQTask>(*this, fixedAxisDAQ_, daqPlan);
        if (!daqResult)
        {
            appStatus_.showMessage("DAQ 任务失败 / 取消");
            ok = false;
        }
        else
        {
            processor_.submit(std::make_shared<ProcessTask>(
                ResultBase::takeFrame(std::move(daqResult)),
                /*save=*/true,
                sessionStart,
                QStringLiteral("FixedAxis")));
            appStatus_.showMessage("单轴完成");
        }
    }

    // ── release ──
    releaseLockDAQ(fixedAxisDAQ_);
    releaseLockPTZ(fixedAxisPTZ_);
    fixedAxisDAQ_.reset();
    fixedAxisPTZ_.reset();
    co_return ok;
}

// ============================================================
// 模块二：DAQ 设备测试
// ============================================================
QCoro::Task<bool> RUNManager::runDAQTestCoro(int durationSec, bool save)
{
    const QDateTime sessionStart = QDateTime::currentDateTime();

    // ── acquire ──
    daqTestDAQ_ = tryLockDAQ();
    if (!daqTestDAQ_)
    {
        appStatus_.showMessage("DAQ 已被占用或未连接");
        co_return false;
    }

    // ── work ──
    appStatus_.showMessage(QString("DAQ 测试采集中 (%1 秒)%2...")
                               .arg(durationSec)
                               .arg(save ? "（落盘）" : "（不落盘）"));
    std::shared_ptr<DAQTask> plan = std::make_shared<DAQTask>(durationSec);
    auto result = co_await TaskAwaiter<DAQTask>(*this, daqTestDAQ_, plan);

    const bool ok = static_cast<bool>(result);
    if (ok)
    {
        processor_.submit(std::make_shared<ProcessTask>(
            ResultBase::takeFrame(std::move(result)),
            save,
            sessionStart,
            QStringLiteral("DAQTest")));
        appStatus_.showMessage("DAQ 测试完成");
    }
    else
    {
        appStatus_.showMessage("DAQ 测试失败 / 取消");
    }

    // ── release ──
    releaseLockDAQ(daqTestDAQ_);
    daqTestDAQ_.reset();
    co_return ok;
}

// ============================================================
// 模块三：PTZ 设备测试（角度 / 方向共享槽位）
// ============================================================
QCoro::Task<bool> RUNManager::runPTZAngleTestCoro(double hAngle, double vAngle)
{
    // ── acquire ──
    ptzTestPTZ_ = tryLockPTZ();
    if (!ptzTestPTZ_)
    {
        appStatus_.showMessage("PTZ 已被占用或未连接");
        co_return false;
    }

    // ── work ──
    appStatus_.showMessage(QString("PTZ 测试转向 (%1°, %2°)...")
                               .arg(hAngle, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
    std::shared_ptr<PTZTask> plan =
        std::make_shared<PTZAngleTask>(hAngle, vAngle);
    auto result = co_await TaskAwaiter<PTZTask>(*this, ptzTestPTZ_, plan);

    const bool ok = static_cast<bool>(result);
    appStatus_.showMessage(ok ? "PTZ 角度测试到位" : "PTZ 角度测试失败 / 取消");

    // ── release ──
    releaseLockPTZ(ptzTestPTZ_);
    ptzTestPTZ_.reset();
    co_return ok;
}

// 方向运动靠"硬限位"自然终止；中途松开按键 → cancelPTZ → null。
QCoro::Task<bool> RUNManager::runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
{
    // ── acquire ──
    ptzTestPTZ_ = tryLockPTZ();
    if (!ptzTestPTZ_)
    {
        appStatus_.showMessage("PTZ 已被占用或未连接");
        co_return false;
    }

    // ── work ──
    appStatus_.showMessage("PTZ 方向运动中...");
    std::shared_ptr<PTZTask> plan =
        std::make_shared<PTZDirecTask>(dir, hSpeed, vSpeed);
    auto result = co_await TaskAwaiter<PTZTask>(*this, ptzTestPTZ_, plan);

    const bool ok = static_cast<bool>(result);
    appStatus_.showMessage(ok ? "PTZ 到限位停止" : "PTZ 方向运动停止");

    // ── release ──
    releaseLockPTZ(ptzTestPTZ_);
    ptzTestPTZ_.reset();
    co_return ok;
}
