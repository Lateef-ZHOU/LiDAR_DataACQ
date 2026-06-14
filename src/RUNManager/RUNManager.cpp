#include "RUNManager.h" // 含 RunCoro.h（RunCoro + promise 上下文 + TaskAwaiter）

// ============================================================
// RUNManager 协程体——5 个 runXxxCoro 的状态机逻辑
//
// 协程两段式（acquire → work），释放交给 RAII：
//   ① acquire：Locker 现场 new 一把 per-run 锁 + 逐台 tryLock + 失败提示 + 早退
//   ② work：   任务编排 + 等结果（co_await TaskAwaiter，锁句柄经 locker.lock() 传入）
//   ③ release：协程顶部那个 Locker，任何退出（早退 / 失败 / 取消 / 帧销毁）都自动
//             releaseLock 并销毁锁——设备 / promise 的 weak 随之过期。
//
// 取消：stop 不碰设备，走 xxxCoro_.cancel() → 协程 promise.cancel() → 当前设备
//   cancel → finishRun(null) → Task.deliver 闪 null 恢复协程 → co_return → Locker
//   释放并销毁锁。设备断联则经 device.lock_（weak）→ requestCancel → 同一 promise.cancel
//   （promise 首挂时已把监听挂在那把 per-run 锁上）。
// ============================================================

// ============================================================
// 模块一：单轴 RUN
// ============================================================
// tag 入参——单轴是独立采集用户，start 传它的指纹。Locker 构造即 new 一把 per-run 锁
// 并一把抓 PTZ+DAQ+sleep（任一失败短路），operator bool 报成败；释放 + 销毁锁由 Locker 兜。
RunCoro RUNManager::runFixedAxisCoro(double hAngle, double vAngle, int durationSec,
                                     int gapSec, bool save, QString tag)
{
    // ── acquire + release（RAII）──：构造即 new 一把 per-run 锁并加锁，任何出口都
    //    释放并销毁它（设备 / promise 的 weak 随之过期）。
    Locker locker(ptz_, daq_, sleep_);
    if (!locker)
    {
        appStatus_.showMessage("云台 / 采集卡 / 等待器 已被占用或 设备 未连接");
        co_return false;
    }

    // ── work ──
    while (true)
    {
        const QDateTime sessionTime = QDateTime::currentDateTime();
        appStatus_.showMessage(QString("云台 前往角度 (%1°, %2°)...").arg(hAngle, 0, 'f', 2).arg(vAngle, 0, 'f', 2));
        auto ptzResult = co_await TaskAwaiter<SerialDevice>(
            ptz_, locker.lock(), std::make_shared<PTZAngleTask>(hAngle, vAngle));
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
                sleep_, locker.lock(), std::make_shared<SleepTask>(gapSec * 1000));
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
            daq_, locker.lock(), std::make_shared<DAQTask>(durationSec));
        if (!daqResult)
        {
            appStatus_.showMessage("采集卡 任务失败 / 采集取消");
            co_return false;
        }
        processor_.submit(std::make_shared<ProcessTask>(
            ResultBase::takeFrame(std::move(daqResult)), save, sessionTime, tag));
    }
}

// ============================================================
// 模块一·多轴：手动 / 等距四轴（共用一个函数体）
// ============================================================
// 结构照搬单轴，多一层"4 个水平角"的内循环；一轮 4 个角共用同一 sessionTime，
// 让 FrameProcessor 的 4 长度移位器凑成一条风廓线。tag 入参，手动 / 等距各传自己的
// ——三者是不同采集用户，各占协程槽、各自 new 自己的 per-run 锁；设备层互斥保证只跑一个。
RunCoro RUNManager::runFourAxisCoro(std::array<double, 4> hAngles, double vAngle,
                                    int durationSec, int gapSec, bool save,
                                    QString tag)
{
    Locker locker(ptz_, daq_, sleep_);
    if (!locker)
    {
        appStatus_.showMessage("云台 / 采集卡 / 等待器 已被占用或 设备 未连接");
        co_return false;
    }

    // ── work ──
    while (true)
    {
        const QDateTime sessionTime = QDateTime::currentDateTime(); // 一轮 4 个角共用
        appStatus_.showMessage(QString("开始本次 四轴 采集 [%1]").arg(tag));

        for (int i = 0; i < static_cast<int>(hAngles.size()); ++i)
        {
            const double h = hAngles[i];

            // ① 云台到位
            appStatus_.showMessage(QString("云台 前往轴 %1/4 角度 (%2°, %3°)...")
                                       .arg(i + 1)
                                       .arg(h, 0, 'f', 2)
                                       .arg(vAngle, 0, 'f', 2));
            auto ptzResult = co_await TaskAwaiter<SerialDevice>(
                ptz_, locker.lock(), std::make_shared<PTZAngleTask>(h, vAngle));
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
                    sleep_, locker.lock(), std::make_shared<SleepTask>(gapSec * 1000));
                if (!gapResult)
                {
                    appStatus_.showMessage("沉降等待 任务失败 / 采集取消");
                    co_return false;
                }
            }

            // ③ 数采
            appStatus_.showMessage(QString("轴 %1/4 开始采集 (%2 秒)%3...")
                                       .arg(i + 1)
                                       .arg(durationSec)
                                       .arg(save ? "（落盘）" : "（不落盘）"));
            auto daqResult = co_await TaskAwaiter<PcapDevice>(
                daq_, locker.lock(), std::make_shared<DAQTask>(durationSec));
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
RunCoro RUNManager::runDAQTestCoro(int durationSec, bool save)
{
    Locker locker(daq_);
    if (!locker)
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
            daq_, locker.lock(), std::make_shared<DAQTask>(durationSec));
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
RunCoro RUNManager::runPTZAngleTestCoro(double hAngle, double vAngle)
{
    Locker locker(ptz_);
    if (!locker)
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }

    appStatus_.showMessage(QString("云台 前往角度 (%1°, %2°)...")
                               .arg(hAngle, 0, 'f', 2)
                               .arg(vAngle, 0, 'f', 2));
    auto result = co_await TaskAwaiter<SerialDevice>(
        ptz_, locker.lock(), std::make_shared<PTZAngleTask>(hAngle, vAngle));
    if (!result)
    {
        appStatus_.showMessage("云台 任务失败 / 测试取消");
        co_return false;
    }
    appStatus_.showMessage("云台 角度测试到位");
    co_return true;
}

// 方向运动靠"硬限位"自然终止；中途松开按键 → stopPTZ → ptzTestCoro_.cancel → null。
RunCoro RUNManager::runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
{
    Locker locker(ptz_);
    if (!locker)
    {
        appStatus_.showMessage("云台 已被占用或 设备 未连接");
        co_return false;
    }

    appStatus_.showMessage(QString("云台 前往方向：%1\tH%2\tV%3")
                               .arg(PelcoD::directionToString(dir))
                               .arg(hSpeed)
                               .arg(vSpeed));
    auto result = co_await TaskAwaiter<SerialDevice>(
        ptz_, locker.lock(), std::make_shared<PTZDirecTask>(dir, hSpeed, vSpeed));
    if (!result)
    {
        appStatus_.showMessage("云台 任务失败 / 测试取消");
        co_return false;
    }
    appStatus_.showMessage("云台 到限位停止");
    co_return true;
}
