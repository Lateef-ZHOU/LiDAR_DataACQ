#include "RUNManager.h"  // 含 RunTask.h（RunTask + TaskAwaiter + TaskAwaiterBase）

// ============================================================
// RUNManager 协程体——5 个 runXxxCoro 的状态机逻辑
//
// 协程两段式（acquire → work），释放交给 RAII：
//   ① acquire：拿锁 + 失败提示 + 早退
//   ② work：   任务编排 + 等结果（co_await TaskAwaiter）
//   ③ release：协程顶部一个 ScopeGuard，任何退出（早退 / 失败 / 取消 / 帧销毁）
//             都自动释放本模块的锁——不再每个 co_return 手动 releaseLock。
//
// 取消：stop 不碰设备，走 xxxCoro_.requestStop() → 当前等待器 → 设备 cancel
//   → finishRun(null) → 协程恢复拿 null → co_return → ScopeGuard 释放锁。
//   设备断联同理，只是触发方是等待器自己监听的 lock->deviceLost 信号。
// ============================================================

// ============================================================
// 模块一：单轴 RUN
// ============================================================
// lock / tag 入参——单轴是独立采集用户，start 传它自己的锁与指纹。acquire 期
// 同步无挂起，逐台 tryLock（PTZ→DAQ→sleep）；释放由 ScopeGuard 兜（含部分
// acquire 失败：未拿到的设备 releaseLock 是 no-op）。
RunTask RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec,
                                     int gapSec, bool save, DeviceLockPtr lock, QString tag)
{
    // ── release（RAII）──：任何出口都释放本模块三把锁。
    Locker locker(lock, ptz_, daq_, sleep_);

    // ── acquire ──
    if (!ptz_.tryLock(lock))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }
    if (!daq_.tryLock(lock))
    {
        appStatus_.showMessage("采集卡 已被占用或 设备 未连接");
        co_return false;
    }
    if (!sleep_.tryLock(lock))
    {
        appStatus_.showMessage("等待器 已被占用或 设备 未连接");
        co_return false;
    }

    // ── work ──
    while (true)
    {
        appStatus_.showMessage("开始本次 单轴 采集");
        const QDateTime sessionTime = QDateTime::currentDateTime();
        appStatus_.showMessage(QString("云台 前往角度 (%1°, %2°)...").arg(hAngle, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
        auto ptzResult = co_await TaskAwaiter<SerialDevice>(
            ptz_, lock, std::make_shared<PTZAngleTask>(hAngle, vAngle));
        if (!ptzResult)
        {
            appStatus_.showMessage("云台 任务失败 / 采集取消");
            co_return false;
        }

        // PTZ 已到位但物理上未必停稳——等 gapSec 让它沉降（可取消等待）。
        if (gapSec > 0)
        {
            appStatus_.showMessage(QString("沉降等待 (%1 秒)...").arg(gapSec));
            auto gapResult = co_await TaskAwaiter<SleepDevice>(
                sleep_, lock, std::make_shared<SleepTask>(gapSec * 1000));
            if (!gapResult)
            {
                appStatus_.showMessage("沉降等待 任务失败 / 采集取消");
                co_return false;
            }
        }

        appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                   .arg(durationSec)
                                   .arg(save ? "（落盘）" : "（不落盘）"));
        auto daqResult = co_await TaskAwaiter<PcapDevice>(
            daq_, lock, std::make_shared<DAQTask>(durationSec));
        if (!daqResult)
        {
            appStatus_.showMessage("采集卡 任务失败 / 采集取消");
            co_return false;
        }

        processor_.submit(std::make_shared<ProcessTask>(
            ResultBase::takeFrame(std::move(daqResult)), save, sessionTime, tag));
        appStatus_.showMessage("本次 单轴 采集完成");
    }
}

// ============================================================
// 模块一·多轴：手动 / 等距四轴（共用一个函数体）
// ============================================================
// 结构照搬单轴，多一层"4 个水平角"的内循环；一轮 4 个角共用同一 sessionTime，
// 让 FrameProcessor 的 4 长度移位器凑成一条风廓线。lock / tag 入参，手动 / 等距
// 各传自己的——三者是不同采集用户，各持锁、各占协程槽；设备层互斥保证只跑一个。
RunTask RUNManager::runFourAxisCoro(std::array<double, 4> hAngles, double vAngle,
                                    int durationSec, int gapSec, bool save,
                                    DeviceLockPtr lock, QString tag)
{
    Locker locker(lock, ptz_, daq_, sleep_);

    // ── acquire ──
    if (!ptz_.tryLock(lock))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }
    if (!daq_.tryLock(lock))
    {
        appStatus_.showMessage("采集卡 已被占用或 设备 未连接");
        co_return false;
    }
    if (!sleep_.tryLock(lock))
    {
        appStatus_.showMessage("等待器 已被占用或 设备 未连接");
        co_return false;
    }

    // ── work ──
    while (true)
    {
        const QDateTime sessionTime = QDateTime::currentDateTime();  // 一轮 4 个角共用
        appStatus_.showMessage(QString("开始本次 四轴 采集 [%1]").arg(tag));

        for (int i = 0; i < static_cast<int>(hAngles.size()); ++i)
        {
            const double h = hAngles[i];

            // ① 云台到位
            appStatus_.showMessage(QString("云台 前往轴 %1/4 角度 (%2°, %3°)...")
                                       .arg(i + 1).arg(h, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
            auto ptzResult = co_await TaskAwaiter<SerialDevice>(
                ptz_, lock, std::make_shared<PTZAngleTask>(h, vAngle));
            if (!ptzResult)
            {
                appStatus_.showMessage("云台 任务失败 / 采集取消");
                co_return false;
            }

            // ② 沉降等待（可取消）
            if (gapSec > 0)
            {
                appStatus_.showMessage(QString("沉降等待 (%1 秒)...").arg(gapSec));
                auto gapResult = co_await TaskAwaiter<SleepDevice>(
                    sleep_, lock, std::make_shared<SleepTask>(gapSec * 1000));
                if (!gapResult)
                {
                    appStatus_.showMessage("沉降等待 任务失败 / 采集取消");
                    co_return false;
                }
            }

            // ③ 数采
            appStatus_.showMessage(QString("轴 %1/4 开始采集 (%2 秒)%3...")
                                       .arg(i + 1).arg(durationSec)
                                       .arg(save ? "（落盘）" : "（不落盘）"));
            auto daqResult = co_await TaskAwaiter<PcapDevice>(
                daq_, lock, std::make_shared<DAQTask>(durationSec));
            if (!daqResult)
            {
                appStatus_.showMessage("采集卡 任务失败 / 采集取消");
                co_return false;
            }

            // ④ 投帧（4 帧同 sessionTime，FrameProcessor 据此分组算风廓线）
            processor_.submit(std::make_shared<ProcessTask>(
                ResultBase::takeFrame(std::move(daqResult)), save, sessionTime, tag));
        }

        appStatus_.showMessage(QString("本次 四轴 采集完成 [%1]").arg(tag));
    }
}

// ============================================================
// 模块二：DAQ 设备测试
// ============================================================
RunTask RUNManager::runDAQTestCoro(int durationSec, bool save)
{
    Locker locker(daqTestLock_, daq_);

    // ── acquire ──
    if (!daq_.tryLock(daqTestLock_))
    {
        appStatus_.showMessage("采集卡 已被占用或 设备 未连接");
        co_return false;
    }

    // ── work ──
    const QDateTime sessionTime = QDateTime::currentDateTime();
    while (true)
    {
        appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                   .arg(durationSec)
                                   .arg(save ? "（落盘）" : "（不落盘）"));
        auto daqResult = co_await TaskAwaiter<PcapDevice>(
            daq_, daqTestLock_, std::make_shared<DAQTask>(durationSec));
        if (!daqResult)
        {
            appStatus_.showMessage("采集卡 任务失败 / 测试取消");
            co_return false;
        }
        processor_.submit(std::make_shared<ProcessTask>(
            ResultBase::takeFrame(std::move(daqResult)), save, sessionTime,
            QStringLiteral("DAQTest")));
    }
}

// ============================================================
// 模块三：PTZ 设备测试（角度 / 方向共享槽位）
// ============================================================
RunTask RUNManager::runPTZAngleTestCoro(double hAngle, double vAngle)
{
    Locker locker(ptzTestLock_, ptz_);

    if (!ptz_.tryLock(ptzTestLock_))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }

    appStatus_.showMessage(QString("云台 前往角度 (%1°, %2°)...")
                               .arg(hAngle, 0, 'f', 2)
                               .arg(vAngle, 0, 'f', 2));
    auto result = co_await TaskAwaiter<SerialDevice>(
        ptz_, ptzTestLock_, std::make_shared<PTZAngleTask>(hAngle, vAngle));
    if (!result)
    {
        appStatus_.showMessage("云台 任务失败 / 测试取消");
        co_return false;
    }
    appStatus_.showMessage("云台 角度测试到位");
    co_return true;
}

// 方向运动靠"硬限位"自然终止；中途松开按键 → stopPTZ → requestStop → null。
RunTask RUNManager::runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
{
    Locker locker(ptzTestLock_, ptz_);

    if (!ptz_.tryLock(ptzTestLock_))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }

    appStatus_.showMessage(QString("云台 前往方向：%1\tH%2\tV%3")
                               .arg(PelcoD::directionToString(dir))
                               .arg(hSpeed)
                               .arg(vSpeed));
    auto result = co_await TaskAwaiter<SerialDevice>(
        ptz_, ptzTestLock_, std::make_shared<PTZDirecTask>(dir, hSpeed, vSpeed));
    if (!result)
    {
        appStatus_.showMessage("云台 任务失败 / 测试取消");
        co_return false;
    }
    appStatus_.showMessage("云台 到限位停止");
    co_return true;
}
