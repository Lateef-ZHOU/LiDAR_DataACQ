#include "RUNManager.h"
#include "TaskAwaiter.h"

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
// 与四轴一致，把 lock / tag 提成入参——单轴是独立的采集用户，start 里传它
// 自己的那把锁与指纹。acquire 期同步无挂起，逐台 tryLock（PTZ→DAQ→sleep），
// 中途失败按序归还已得的。lock 的 deviceLost 已在 ctor 连到 stopFixedAxis：
// 任一设备断联连坐停本模块。
QCoro::Task<bool> RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec,
                                               int gapSec, bool save, DeviceLockPtr lock, QString tag)
{
    // ── acquire ──（锁是持久成员，直接 tryLock 即可）
    if (!ptz_.tryLock(lock))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }
    if (!daq_.tryLock(lock))
    {
        appStatus_.showMessage("采集卡 已被占用或 设备 未连接");
        ptz_.releaseLock(lock);
        co_return false;
    }
    if (!sleep_.tryLock(lock))
    {
        appStatus_.showMessage("等待器 已被占用或 设备 未连接");
        ptz_.releaseLock(lock);
        daq_.releaseLock(lock);
        co_return false;
    }
    while (true)
    {
        appStatus_.showMessage("开始本次 单轴 采集");
        const QDateTime sessionTime = QDateTime::currentDateTime();
        std::shared_ptr<PTZTask> ptzPlan =
            std::make_shared<PTZAngleTask>(hAngle, vAngle);
        appStatus_.showMessage(QString("云台 前往角度 (%1°, %2°)...").arg(hAngle, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
        auto ptzResult = co_await TaskAwaiter<SerialDevice>(ptz_, lock, ptzPlan);
        if (!ptzResult)
        {
            appStatus_.showMessage("云台 任务失败 / 采集取消");
            ptz_.releaseLock(lock);
            daq_.releaseLock(lock);
            sleep_.releaseLock(lock);
            co_return false;
        }
        // PTZ 已到位，但物理上未必停稳——等 gapSec 让它沉降。用 SleepDevice
        // 做可取消等待：stopFixedAxis / 断联会 cancel sleep_，等待立即作废
        // （不像裸 sleep 那样卡死协程）。TaskAwaiter<SleepDevice> 直接复用。
        if (gapSec > 0)
        {
            appStatus_.showMessage(QString("沉降等待 (%1 秒)...").arg(gapSec));
            auto gapResult = co_await TaskAwaiter<SleepDevice>(
                sleep_, lock, std::make_shared<SleepTask>(gapSec * 1000));
            if (!gapResult)
            {
                appStatus_.showMessage("沉降等待 任务失败 / 采集取消");
                ptz_.releaseLock(lock);
                daq_.releaseLock(lock);
                sleep_.releaseLock(lock);
                co_return false;
            }
        }
        appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
        .arg(durationSec)
        .arg(save ? "（落盘）" : "（不落盘）"));
        std::shared_ptr<DAQTask> daqPlan = std::make_shared<DAQTask>(durationSec);
        auto daqResult = co_await TaskAwaiter<PcapDevice>(daq_, lock, daqPlan);
        if (!daqResult)
        {
            appStatus_.showMessage("采集卡 任务失败 / 采集取消");
            ptz_.releaseLock(lock);
            daq_.releaseLock(lock);
            sleep_.releaseLock(lock);
            co_return false;
        }
        auto processorPlan = std::make_shared<ProcessTask>(
            ResultBase::takeFrame(std::move(daqResult)),
            save,
            sessionTime,
            tag);
        processor_.submit(processorPlan);
        appStatus_.showMessage("本次 单轴 采集完成");
    }
}

// ============================================================
// 模块一·多轴：手动 / 等距四轴（共用一个函数体）
// ============================================================
// 结构照搬单轴，只多一层"4 个水平角"的内循环。关键差异：一轮 4 个角共用同一
// 个 sessionTime，让 FrameProcessor 的 4 长度移位器把这 4 帧凑成一条风廓线。
//
// lock / tag 是入参（手动 / 等距各传自己的）：手动四轴、等距四轴、单轴是三个
// 不同的采集用户，各持一把锁、一个协程槽；本函数体被两个四轴用户复用，acquire
// / cancel / 落盘全认传进来的 lock 与 tag。设备层互斥保证三者同时只跑一个。
QCoro::Task<bool> RUNManager::runFourAxisCoro(std::array<double, 4> hAngles, double vAngle,
                                              int durationSec, int gapSec, bool save,
                                              DeviceLockPtr lock, QString tag)
{
    // ── acquire ──（锁是调用方的持久成员，直接 tryLock 即可）
    if (!ptz_.tryLock(lock))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }
    if (!daq_.tryLock(lock))
    {
        appStatus_.showMessage("采集卡 已被占用或 设备 未连接");
        ptz_.releaseLock(lock);
        co_return false;
    }
    if (!sleep_.tryLock(lock))
    {
        appStatus_.showMessage("等待器 已被占用或 设备 未连接");
        ptz_.releaseLock(lock);
        daq_.releaseLock(lock);
        co_return false;
    }

    while (true)
    {
        // 一轮 4 个角共用一个 sessionTime → FrameProcessor 凑成一条风廓线
        const QDateTime sessionTime = QDateTime::currentDateTime();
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
                ptz_.releaseLock(lock);
                daq_.releaseLock(lock);
                sleep_.releaseLock(lock);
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
                    ptz_.releaseLock(lock);
                    daq_.releaseLock(lock);
                    sleep_.releaseLock(lock);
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
                ptz_.releaseLock(lock);
                daq_.releaseLock(lock);
                sleep_.releaseLock(lock);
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
QCoro::Task<bool> RUNManager::runDAQTestCoro(int durationSec, bool save)
{
    // ── acquire ──（锁是持久成员，deviceLost 已在 ctor 连到 stopDAQTest）
    if (!daq_.tryLock(daqTestLock_))
    {
        appStatus_.showMessage("采集卡 已被占用或 设备 未连接");
        co_return false;
    }
    const QDateTime sessionTime = QDateTime::currentDateTime();
    // ── work ──
    while (true)
    {
        appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                   .arg(durationSec)
                                   .arg(save ? "（落盘）" : "（不落盘）"));
        std::shared_ptr<DAQTask> plan = std::make_shared<DAQTask>(durationSec);
        auto daqResult = co_await TaskAwaiter<PcapDevice>(daq_, daqTestLock_, plan);
        if (!daqResult)
        {
            appStatus_.showMessage("采集卡 任务失败 / 测试取消");
            daq_.releaseLock(daqTestLock_);
            co_return false;
        }
        auto processorPlan = std::make_shared<ProcessTask>(
            ResultBase::takeFrame(std::move(daqResult)),
            save,
            sessionTime,
            QStringLiteral("DAQTest"));
        processor_.submit(processorPlan);
    }
}

// ============================================================
// 模块三：PTZ 设备测试（角度 / 方向共享槽位）
// ============================================================
QCoro::Task<bool> RUNManager::runPTZAngleTestCoro(double hAngle, double vAngle)
{
    // ── acquire ──（锁是持久成员，deviceLost 已在 ctor 连到 stopPTZ）
    if (!ptz_.tryLock(ptzTestLock_))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }

    // ── work ──
    appStatus_.showMessage(QString("云台 前往角度 (%1°, %2°)...")
                               .arg(hAngle, 0, 'f', 2)
                               .arg(vAngle, 0, 'f', 2));
    std::shared_ptr<PTZTask> plan =
        std::make_shared<PTZAngleTask>(hAngle, vAngle);
    auto result = co_await TaskAwaiter<SerialDevice>(ptz_, ptzTestLock_, plan);
    if (!result)
    {
        appStatus_.showMessage("云台 任务失败 / 测试取消");
        ptz_.releaseLock(ptzTestLock_);
        co_return false;
    }
    // ── release ──
    ptz_.releaseLock(ptzTestLock_);
    co_return true;
}

// 方向运动靠"硬限位"自然终止；中途松开按键 → ptz_.cancel → null。
QCoro::Task<bool> RUNManager::runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
{
    // ── acquire ──（锁是持久成员，deviceLost 已在 ctor 连到 stopPTZ）
    if (!ptz_.tryLock(ptzTestLock_))
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }

    // ── work ──
    appStatus_.showMessage(QString("云台 前往方向：%1\tH%2\tV%3")
                               .arg(PelcoD::directionToString(dir))
                               .arg(hSpeed)
                               .arg(vSpeed));
    std::shared_ptr<PTZTask> plan =
        std::make_shared<PTZDirecTask>(dir, hSpeed, vSpeed);
    auto result = co_await TaskAwaiter<SerialDevice>(ptz_, ptzTestLock_, plan);

    if (!result)
    {
        appStatus_.showMessage("云台 任务失败 / 测试取消");
        ptz_.releaseLock(ptzTestLock_);
        co_return false;
    }
    // ── release ──
    ptz_.releaseLock(ptzTestLock_);
    co_return true;
}
