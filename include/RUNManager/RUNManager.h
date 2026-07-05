#pragma once
#include <functional>
#include "RUNManager/RunCoro.h"
#include "RUNManager/RunPlan.h"   // 世界目标 → 已排序/校验的云台波束序列
#include "Algorithm/SO3.h"   // Actuation（零位标定 / 云台测试角与速度入参）
#include "Device/Serial/SerialDevice.h" // SerialDevice（同文件含 SerialSession / SerialHandle）
#include "Device/Pcap/PcapDevice.h"     // PcapDevice（同文件含 PcapSession / PcapHandle）
#include "Device/Sleep/SleepDevice.h"   // SleepDevice（可取消的定时等待；同文件含 SleepSession / SleepHandle）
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
//   · 单轴 / 多轴 RUN  —— 一把锁，授权 GMB + DAQ 两台设备
//   · GMB 设备测试     —— 一把锁，仅授权 GMB（角度模式 / 方向模式）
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
//   断联连坐：单轴跑一半 GMB 掉线，ptz_ 经本 run 共享锁 requestCancel，唤醒挂在 DAQ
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
    // 3D 控制器不再由上层注入：改由本层的 processor_ 拥有（下层数据引擎，见 FrameProcessor.h）。
    // ctor 收 showMsg 转给 processor_ 造两路控制器；2D / 风羽图仍是上层 AppWindow 的 widget，按引用注入。
    explicit RUNManager(const AppStatusBar &statusBar,
                        const std::function<void(const QString &)> &showMsg,
                        QCP2DBase &hom2D, QCP2DBase &cdl2D,
                        WindBarbChart &homBarb, WindBarbChart &cdlBarb,
                        QObject *parent = nullptr)
        : QObject(parent),
          ptz_(statusBar, this),
          daq_(statusBar, this),
          sleep_(statusBar, this),
          processor_(showMsg, hom2D, cdl2D, homBarb, cdlBarb), // worker 线程内创建，无 moveToThread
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

    // ── 下层 3D 控制器（processor_ 拥有）转发给上层 AppWindow 装配 VTKTab ──
    [[nodiscard]] VTK3DController &hom3DController() { return processor_.hom3DController(); }
    [[nodiscard]] VTK3DController &cdl3DController() { return processor_.cdl3DController(); }

    // ╔══ 模块一：采集 RUN（单轴 / 四轴统一）════════════════╗
    // 单轴与四轴只差"几个世界目标",这层差异整个收进 RunPlan：借标定对象把 1 或 4 个世界目标换算成
    // 云台指令(已按水平角升序、校验过俯仰范围)。协程体只管"逐个目标 GMB→沉降→数采、一轮共用
    // sessionTime",故二者合一为 runAcqCoro，共用一个槽 / 一个 stop。
    //
    // 入参收零位标定 zeroPose（Actuation）+ 世界目标(1 或 4 方位 + 单高度)。plan 构造期借 zeroPose 经
    // SO3 无状态变换把每束的 target/world/phase 全算好（坐标变换已下沉 SO3，无需标定对象）。
    //
    // start 只判两件事：协程槽空闲(占着即正在跑,幂等返回) + 计划有效(俯仰越界则拒绝)。
    // 拿锁 / 报错 / 收尾全在协程体里做，跟 release 路径对称。tag 入参分采集页落盘指纹。
    bool startAcq(Actuation zeroPose, QVector<double> worldAzimuths, double worldElevation,
                  int durationSec, QString tag)
    {
        if (!acqCoro_.isReady())
        {
            appStatus_.showMessage("采集正在进行中");
            return false;
        }
        RunPlan plan(zeroPose, worldAzimuths, worldElevation, SerialTask::kModel); // 云台模型由 SerialTask（高层协议层）持有
        if (!plan.valid())
        {
            appStatus_.showMessage("目标经站点标定换算后超出云台关节作动范围，已拒绝采集");
            return false;
        }
        // gapSec（云台沉降等待）用本模块自持默认；save 暂固定 true。
        acqCoro_ = runAcqCoro(std::move(plan), durationSec,
                              kSettleSec, /*save=*/true, std::move(tag));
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

    // ╔══ 模块三：GMB 设备测试（仅占 GMB 锁）════════════════╗
    // 角度模式和方向模式共享 GMB 测试槽位（同一时刻只能一种）。
    bool startGMBAngleTest(Actuation target)
    {
        if (!ptzTestCoro_.isReady())
        {
            appStatus_.showMessage("云台 角度测试正在进行中");
            return false;
        }
        ptzTestCoro_ = runGMBAngleTestCoro(std::move(target));
        return true;
    }

    bool startGMBDirecTest(Actuation velocity)
    {
        if (!ptzTestCoro_.isReady())
        {
            appStatus_.showMessage("云台 方向测试正在进行中");
            return false;
        }
        ptzTestCoro_ = runGMBDirecTestCoro(std::move(velocity));
        return true;
    }

    void stopGMB()
    {
        ptzTestCoro_.cancel();
        appStatus_.showMessage("云台 测试已停止");
    }

private:
    // 云台沉降等待默认（秒）：本模块自持默认值，不经 AppWindow/AppConfig（谁用谁定）。
    static constexpr int kSettleSec = 2;

    // ── 协程任务体（header-only 内联）────────────────────────
    // 返回 RunCoro（协程惯用法，自身即返回类型）：movability 在 RunCoro 自己身上，
    // 按值灌进下面的协程槽，重赋值即移动赋值（停旧帧 + 接管新帧）。合并后协程已极简，
    // 不再单开 .cpp。

    // 采集（单轴 / 四轴统一）：RunPlan 已把 1 或 4 束算好排好，每束自带 target（云台指令）/ world
    // （真实世界朝向，喂 ProcessTask）/ phase（风廓线角色）；coro 只迭代 plan：逐束 GMB→沉降→数采，
    // 一轮共用 sessionTime。plan 按值入参（startAcq move 入），活过整条协程；标定对象已在 startAcq
    // 用完即弃，coro 不持有它。Locker 现场 new per-run 锁，任何出口 RAII 释放并销毁。
    // 风廓线累积靠每束 phase（First 清旧+起组 / Middle 续 / Last 反演），目标数 <4（单轴）则全 None。
    RunCoro runAcqCoro(RunPlan plan, int durationSec, int gapSec, bool save, QString tag)
    {
        Locker locker(ptz_, daq_, sleep_);
        if (!locker)
        {
            appStatus_.showMessage("云台 / 采集卡 / 等待器 已被占用或 设备 未连接");
            co_return false;
        }

        while (true)
        {
            const QDateTime sessionTime = QDateTime::currentDateTime(); // 一轮所有目标共用
            for (const RunPlan::Beam &beam : plan) // plan 自迭代：每束自带 {target, world, phase}
            {
                const Actuation g = beam.target; // {[0]=水平角, [1]=俯仰角}
                // ① 云台到位
                appStatus_.showMessage(QString("云台 前往目标 (%1°, %2°)...")
                                           .arg(g[0], 0, 'f', 2).arg(g[1], 0, 'f', 2));
                auto ptzResult = co_await TaskAwaiter<SerialDevice>(
                    ptz_, locker.lock(), std::make_shared<SerialAngleTask>(g));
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
                    daq_, locker.lock(), std::make_shared<PcapTask>(durationSec));
                if (!daqResult)
                {
                    appStatus_.showMessage("采集卡 任务失败 / 采集取消");
                    co_return false;
                }

                // ④ 投帧（同 sessionTime 分组）——beam.world 即真实世界朝向（plan 预算好），直接填
                //    ProcessTask；beam.phase 已定好本束在风廓线波束组里的位置（None / 首 / 中 / 末）。
                processor_.submit(std::make_shared<ProcessTask>(
                    ResultBase::takeFrame(std::move(daqResult)), save, sessionTime, tag,
                    QDateTime::currentDateTime(), beam.world, beam.phase));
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
                daq_, locker.lock(), std::make_shared<PcapTask>(durationSec));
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

    // 模块三：GMB 角度测试（角度 / 方向共享槽位）
    RunCoro runGMBAngleTestCoro(Actuation target)
    {
        Locker locker(ptz_);
        if (!locker)
        {
            appStatus_.showMessage("云台 已被占用或 设备 未连接");
            co_return false;
        }

        appStatus_.showMessage(QString("云台 前往角度 (%1°, %2°)...")
                                   .arg(target[0], 0, 'f', 2)
                                   .arg(target[1], 0, 'f', 2));
        auto result = co_await TaskAwaiter<SerialDevice>(
            ptz_, locker.lock(), std::make_shared<SerialAngleTask>(std::move(target)));
        if (!result)
        {
            appStatus_.showMessage("云台 任务失败 / 测试取消");
            co_return false;
        }
        appStatus_.showMessage("云台 角度测试到位");
        co_return true;
    }

    // 方向运动靠"硬限位"自然终止；中途松开按键 → stopGMB → ptzTestCoro_.cancel → null。
    RunCoro runGMBDirecTestCoro(Actuation velocity)
    {
        Locker locker(ptz_);
        if (!locker)
        {
            appStatus_.showMessage("云台 已被占用或 设备 未连接");
            co_return false;
        }

        appStatus_.showMessage(QString("云台 方向运动：方位速度 %1\t俯仰速度 %2")
                                   .arg(velocity[0], 0, 'f', 0)
                                   .arg(velocity[1], 0, 'f', 0));
        auto result = co_await TaskAwaiter<SerialDevice>(
            ptz_, locker.lock(), std::make_shared<SerialDirecTask>(std::move(velocity)));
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
    // 时刻最多跑一种（DAQ/GMB 测试可与扫描并发，但都不碰 sleep_）。日后若要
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
