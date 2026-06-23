#pragma once
#include "AppConfig.h"
#include "RUNManager/RunCoro.h"
#include "RUNManager/RunPlan.h" // 世界系↔云台系 坐标变换（消费站点标定 α₀/β/γ）
#include "Device/SerialDevice.h" // SerialDevice + SerialSession + SerialHandle
#include "Device/PcapDevice.h"   // PcapDevice + PcapSession + PcapHandle
#include "Device/SleepDevice.h"  // SleepDevice（可取消的定时等待）+ DeviceLock
#include "FrameProcessor/FrameProcessor.h"
// 本层（采集编排）对 UI 零认知：不 include AppParamUIStore / 任何模块。
// statusBar 与图表 widget 作为"消息 / 数据接收口"由上层注入，按钮接线全在 AppWindow。

// ============================================================
// RUNManager — 单/多轴采集 + 设备独立测试 的协程编排
//
// 持有 ptz_ / daq_ 两台设备（各自是 Device<H,T> 子类——锁骨架在非模板 DeviceBase
// 里，状态机在 Device<H,T>）。RUNManager 不再继承一个"管两台设备的大管理器"，而是
// 把锁操作打到具体设备上：ptz_.tryLock / daq_.submitTask / …。
// 这里只写"协程怎么编排 + 拿到 DAQ 字节后怎么投给 FrameProcessor"。
//
// 一模块一锁（占用的设备由模块决定，锁只有一把）：
//   · 单轴 / 多轴 RUN  —— 一把锁，授权 PTZ + DAQ 两台设备
//   · PTZ 设备测试     —— 一把锁，仅授权 PTZ（角度模式 / 方向模式）
//   · DAQ 设备测试     —— 一把锁，仅授权 DAQ
//
// ============================================================
// "运行模块" = start + stop + 协程体（锁是协程内 per-run，不再是成员）
// ============================================================
// 每个运行模式构成一个完整模块：
//   · start  函数：只判协程槽空闲，启协程（new 锁 / 拿锁 / 报错 / 收尾全在协程内）
//   · stop   函数：调本模块协程的 RunCoro::cancel()——直接 poke promise.cancel
//                  唤醒当前挂起的等待器取消（空闲 / 已结束协程自动 no-op）
//   · 协程体：     acquire 阶段 Locker 现场 new 锁 + 逐台 tryLock；出口 ~Locker
//                  releaseLock 并销毁锁
//
// 跨模块 kill 的安全性：
//   · 每个 stop 只调本模块自己那个 Coro_ 成员的 cancel；模块 B 的协程是另一个变量。
//   · cancel 只能停本协程当前所挂的设备（promise.currentDevice_），够不到别的模块。
//   · 隔离落地为编译期事实——RUNManager 各模块的 RunCoro 成员物理隔离。
//
// 中断信号路径（两种触发，殊途同归汇到 promise.cancel）：
//   · 手动 stop  → 本模块 Coro_.cancel()        ┐
//   · 设备断联   → 设备经 lock_(weak).requestCancel ┘→ promise.cancel → 当前设备.cancel
//     → finishRun(null) → Task.deliver 闪 null 给 Awaiter → 协程恢复 → co_return → ~Locker。
//   断联连坐：单轴跑一半 PTZ 掉线，ptz_ 经本 run 共享锁 requestCancel，唤醒挂在 DAQ
//   上的等待器，协程退出，~Locker 连 daq_ / sleep_ 一起释放并销毁锁。
//
// ============================================================
// 全部 header-only
// ============================================================
// start / stop / 构造 / 析构 / 成员声明 + 4 个 runXxxCoro 协程体都在这个头里。
// 合并单/四轴后协程已极简（差异收进 RunPlan），不再单开 .cpp。
// ============================================================
class RUNManager : public QObject
{
    Q_OBJECT
public:
    explicit RUNManager(const AppStatusBar &statusBar,
                        VTK3DBase &hom3D, VTK3DBase &cdl3D,
                        QCP2DBase &hom2D, QCP2DBase &cdl2D,
                        WindBarbChart &homBarb, WindBarbChart &cdlBarb,
                        QObject *parent = nullptr)
        : QObject(parent),
          ptz_(statusBar, this),
          daq_(statusBar, this),
          sleep_(statusBar, this),
          processor_(hom3D, cdl3D, hom2D, cdl2D, homBarb, cdlBarb), // worker 线程内创建，无 moveToThread
          appStatus_(statusBar)
    {
        // 取消两条路殊途同归到 promise.cancel：手动 stop 经 RunCoro::cancel 直接 poke；
        // 断联经设备 weak 锁的 requestCancel（promise 首挂时登记，见 enterAwait）。
        // 本 ctor 不 connect 任何按钮——UI 接线全在 AppWindow（上层经 handle()/startAcq 调）。
    }

    ~RUNManager() override = default;

    // ── 设备只读访问（AppWindow 透过 handle() 连/断/发非 Plan 指令）──
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }

    // ╔══ 模块一：采集 RUN（单轴 / 四轴统一）════════════════╗
    // 单轴与四轴只差"几个世界目标",这层差异整个收进 RunPlan：它从站点标定换算出
    // 1 或 4 个云台指令(已按水平角升序、校验过俯仰范围)。协程体只管"逐个目标 PTZ→沉
    // 降→数采、一轮共用 sessionTime",故二者合一为 runAcqCoro，共用一个槽 / 一个 stop。
    //
    // start 只判两件事：协程槽空闲(占着即正在跑,幂等返回) + 计划有效(俯仰越界则拒绝)。
    // 拿锁 / 报错 / 收尾全在协程体里做，跟 release 路径对称。tag 入参分采集页落盘指纹。
    bool startAcq(RunPlan plan, int durationSec, QString tag)
    {
        if (!acqCoro_.isReady())
        {
            appStatus_.showMessage("采集正在进行中");
            return false;
        }
        if (!plan.valid())
        {
            appStatus_.showMessage("目标经站点标定换算后云台俯仰越界（须 0~90°），已拒绝采集");
            return false;
        }
        // gapSec（云台沉降等待）暂用配置默认值；save 暂固定 true。
        acqCoro_ = runAcqCoro(std::move(plan), durationSec,
                              AppConfig::RUNFixedAxis::settleSec, /*save=*/true, std::move(tag));
        return true;
    }

    void stopAcq()
    {
        // 不碰设备：直接 poke 本模块协程的 promise.cancel，唤醒当前挂起的等待器，
        // 由它给在跑的那台设备下 cancel → 协程恢复拿 null → co_return → Locker 释放锁。
        acqCoro_.cancel();
        appStatus_.showMessage("采集已停止");
    }

    // ╔══ 模块二：DAQ 设备测试（仅占 DAQ 锁）════════════════╗
    bool startDAQTest(int durationSec, bool save)
    {
        if (!daqTestCoro_.isReady())
        {
            appStatus_.showMessage("采集卡 测试正在进行中");
            return false;
        }
        daqTestCoro_ = runDAQTestCoro(durationSec, save);
        return true;
    }

    void stopDAQTest()
    {
        daqTestCoro_.cancel();
        appStatus_.showMessage("采集卡 测试已停止");
    }

    // ╔══ 模块三：PTZ 设备测试（仅占 PTZ 锁）════════════════╗
    // 角度模式和方向模式共享 PTZ 测试槽位（同一时刻只能一种）。
    bool startPTZAngleTest(double hAngle, double vAngle)
    {
        if (!ptzTestCoro_.isReady())
        {
            appStatus_.showMessage("云台 角度测试正在进行中");
            return false;
        }
        ptzTestCoro_ = runPTZAngleTestCoro(hAngle, vAngle);
        return true;
    }

    bool startPTZDirecTest(PelcoD::Direction dir, int hSpeed, int vSpeed)
    {
        if (!ptzTestCoro_.isReady())
        {
            appStatus_.showMessage("云台 方向测试正在进行中");
            return false;
        }
        ptzTestCoro_ = runPTZDirecTestCoro(dir, hSpeed, vSpeed);
        return true;
    }

    void stopPTZ()
    {
        ptzTestCoro_.cancel();
        appStatus_.showMessage("云台 测试已停止");
    }

private:
    // ── 协程任务体（header-only 内联）────────────────────────
    // 返回 RunCoro（协程惯用法，自身即返回类型）：movability 在 RunCoro 自己身上，
    // 按值灌进下面的协程槽，重赋值即移动赋值（停旧帧 + 接管新帧）。合并后协程已极简，
    // 不再单开 .cpp。

    // 采集（单轴 / 四轴统一）：RunPlan 已把 1 或 4 个云台指令算好排好；coro 遍历目标
    // PTZ→沉降→数采，一轮共用 sessionTime，用 plan.gimbalToWorld 反推真实世界方位角/
    // 高度角填进 ProcessTask（供风廓线）。轮末投 nullptr 让 FrameProcessor 算风廓线；
    // plan 按值入参，拷进协程帧、活过整条协程。Locker 现场 new per-run 锁，任何出口 RAII 释放并销毁。
    // 风廓线累积不再靠轮末 submit(nullptr)：每帧带 ProfilePhase（First 清旧+起组 / Middle 续 /
    // Last 反演），目标数 <4（单轴）则全 None 不累积；半组残留由下一轮 First 清理。
    RunCoro runAcqCoro(RunPlan plan, int durationSec, int gapSec, bool save, QString tag)
    {
        Locker locker(ptz_, daq_, sleep_);
        if (!locker)
        {
            appStatus_.showMessage("云台 / 采集卡 / 等待器 已被占用或 设备 未连接");
            co_return false;
        }

        const auto targets = plan.gimbalTargets();       // {pan, tilt} 云台系指令；1=单轴 / 4=四轴
        const int n = static_cast<int>(targets.size());
        const bool wantProfile = n >= 4;                 // 够 4 束才反演风廓线（单轴 / 测试不累积）

        while (true)
        {
            const QDateTime sessionTime = QDateTime::currentDateTime(); // 一轮所有目标共用
            for (int i = 0; i < n; ++i)
            {
                const RunPlan::Gimbal g = targets[i];
                // ① 云台到位
                appStatus_.showMessage(QString("云台 前往目标 (%1°, %2°)...")
                                           .arg(g.pan, 0, 'f', 2).arg(g.tilt, 0, 'f', 2));
                auto ptzResult = co_await TaskAwaiter<SerialDevice>(
                    ptz_, locker.lock(), std::make_shared<PTZAngleTask>(g.pan, g.tilt));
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
                appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                           .arg(durationSec).arg(save ? "（落盘）" : "（不落盘）"));
                auto daqResult = co_await TaskAwaiter<PcapDevice>(
                    daq_, locker.lock(), std::make_shared<DAQTask>(durationSec));
                if (!daqResult)
                {
                    appStatus_.showMessage("采集卡 任务失败 / 采集取消");
                    co_return false;
                }

                // ④ 投帧（同 sessionTime 分组）——plan 反推真实世界方位角/高度角填进 ProcessTask。
                //    phase 标本帧在风廓线波束组里的位置：不够 4 束 → None（不累积）；否则 首/中/末。
                const RunPlan::World w = plan.gimbalToWorld(g.pan, g.tilt);
                const ProfilePhase phase = !wantProfile ? ProfilePhase::None
                                           : i == 0      ? ProfilePhase::First
                                           : i + 1 == n  ? ProfilePhase::Last
                                                         : ProfilePhase::Middle;
                processor_.submit(std::make_shared<ProcessTask>(
                    ResultBase::takeFrame(std::move(daqResult)), save, sessionTime, tag,
                    QDateTime::currentDateTime(), w.azimuth, w.elevation, phase));
            }
            // 轮末不再投 nullptr：风廓线由本轮 Last 帧触发，下轮 First 帧清理残留。
        }
    }

    // 模块二：DAQ 设备测试（仅占 DAQ 锁）
    RunCoro runDAQTestCoro(int durationSec, bool save)
    {
        Locker locker(daq_);
        if (!locker)
        {
            appStatus_.showMessage("采集卡 已被占用或 设备 未连接");
            co_return false;
        }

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

    // 模块三：PTZ 角度测试（角度 / 方向共享槽位）
    RunCoro runPTZAngleTestCoro(double hAngle, double vAngle)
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
    RunCoro runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed)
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

    // ── 三台设备（各自 Device<H,T> 子类，自带锁骨架）─────
    // 值成员 + parent=this：QObject 析构时各自先从父链摘除，无双删。
    // sleep_ 只需一个：当前占用模式下只有单轴/多轴扫描用得到它，而它们同一
    // 时刻最多跑一种（DAQ/PTZ 测试可与扫描并发，但都不碰 sleep_）。日后若要
    // 多扫描并发各自等待，再多申请几个 SleepDevice 即可——彼此完全独立。
    SerialDevice ptz_;
    PcapDevice daq_;
    SleepDevice sleep_;  // 伪设备：单轴里"云台沉降"的可取消等待（统一 statusBar 构造）

    FrameProcessor processor_; // 拥有，不再是引用
    const AppStatusBar &appStatus_;

    // ── 各模块的协程变量 ───────────────────────────────────
    // 命名套路：<模块>Coro_ 是协程槽，按值持有 RunCoro——start 重赋值（移动赋值）时，
    // RunCoro 自己整套停掉旧帧（teardown：cancel → destroy）再接管新帧；默认空槽（h_ 为
    // null，isReady 真）。锁不再是成员——每次 run 由协程内 Locker 现场 new 一把 per-run
    // 锁，随协程出口而亡（与 Task 对称）。
    //
    // 模块隔离 + 取消：每个 stop 直接 poke 本模块协程的 promise.cancel（RunCoro::cancel），
    // 只动本协程，天然不跨模块；空 / 已结束协程 → no-op。断联连坐则经设备的 weak 锁 →
    // requestCancel 唤醒登记在那把 per-run 锁上的 promise。
    RunCoro acqCoro_;
    RunCoro daqTestCoro_;
    RunCoro ptzTestCoro_;
};
