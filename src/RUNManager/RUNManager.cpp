#include "RUNManager.h"

// ============================================================
// 构造
// ============================================================
RUNManager::RUNManager(const AppStatusBar &statusBar, DataProcessor &processor,
                       QObject *parent)
    : DeviceManager(statusBar, parent),
      processor_(processor), appStatus_(statusBar)
{
}

// ============================================================
// 模块一：单轴 RUN
// ============================================================
bool RUNManager::startFixedAxis(double hAngle, double vAngle, int durationSec)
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

void RUNManager::stopFixedAxis()
{
    if (fixedAxisPTZ_)
        cancelPTZ(fixedAxisPTZ_.get());
    if (fixedAxisDAQ_)
        cancelDAQ(fixedAxisDAQ_.get());
}

// 协程：PTZ 转到位 → DAQ 采集 → 投递。中断 / 失败两条路径都汇入末尾的
// releaseLockXXX + reset。
QCoro::Task<bool> RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec)
{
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

// ============================================================
// 模块二：DAQ 设备测试
// ============================================================
bool RUNManager::startDAQTest(int durationSec, bool save)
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

void RUNManager::stopDAQTest()
{
    if (daqTestDAQ_)
        cancelDAQ(daqTestDAQ_.get());
}

QCoro::Task<bool> RUNManager::runDAQTestCoro(int durationSec, bool save)
{
    appStatus_.showMessage(QString("DAQ 测试采集中 (%1 秒)%2...")
                               .arg(durationSec)
                               .arg(save ? "（落盘）" : "（不落盘）"));
    std::shared_ptr<DAQTask> plan = std::make_shared<DAQTask>(durationSec);
    auto result = co_await TaskAwaiter<DAQTask>(*this, daqTestDAQ_, plan);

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

// ============================================================
// 模块三：PTZ 设备测试（角度 / 方向共享槽位）
// ============================================================
bool RUNManager::startPTZAngleTest(double hAngle, double vAngle)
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

bool RUNManager::startPTZDirecTest(PelcoD::Direction dir, int hSpeed, int vSpeed)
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

void RUNManager::stopPTZ()
{
    if (ptzTestPTZ_)
        cancelPTZ(ptzTestPTZ_.get());
}

QCoro::Task<bool> RUNManager::runPTZAngleTestCoro(double hAngle, double vAngle)
{
    appStatus_.showMessage(QString("PTZ 测试转向 (%1°, %2°)...")
                               .arg(hAngle, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
    std::shared_ptr<PTZTask> plan =
        std::make_shared<PTZAngleTask>(hAngle, vAngle);
    auto result = co_await TaskAwaiter<PTZTask>(*this, ptzTestPTZ_, plan);

    const bool ok = static_cast<bool>(result);
    appStatus_.showMessage(ok ? "PTZ 角度测试到位" : "PTZ 角度测试失败 / 取消");
    releaseLockPTZ(ptzTestPTZ_);
    ptzTestPTZ_.reset();
    co_return ok;
}

// 方向运动靠"硬限位"自然终止；中途松开按键 → cancelPTZ → null。
QCoro::Task<bool> RUNManager::runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
{
    appStatus_.showMessage("PTZ 方向运动中...");
    std::shared_ptr<PTZTask> plan =
        std::make_shared<PTZDirecTask>(dir, hSpeed, vSpeed);
    auto result = co_await TaskAwaiter<PTZTask>(*this, ptzTestPTZ_, plan);

    const bool ok = static_cast<bool>(result);
    appStatus_.showMessage(ok ? "PTZ 到限位停止" : "PTZ 方向运动停止");
    releaseLockPTZ(ptzTestPTZ_);
    ptzTestPTZ_.reset();
    co_return ok;
}
