#pragma once
#include "Device/DeviceCoro.h"
#include "RUNManager/RunPlan.h"   // 世界目标 → 已排序/校验的云台波束序列
#include "Algorithm/SO3.h"   // Actuation（零位标定 / 云台测试角与速度入参）
#include "Device/Serial/sqafGMB/SqafDevice.h" // sqaf 云台官邸（本层是装配根：实例化具体型号，驱动只经族基 SerialDevice&；族根栈随其 include 而来）
#include "Device/Pcap/hfnlDAQ/HfnlDevice.h" // 国实卡官邸（同上，族基 PcapDevice&）
#include "Device/Sleep/stdSleep/StdSleepDevice.h"   // std 睡眠官邸（可取消的定时等待；族根栈在 Device/Sleep/SleepDevice.h）
// 本层（采集编排）对 UI 零认知：不 include 任何 Dock。statusBar 作为"消息口"由上层注入。
// 对处理器零认知：帧连同出处元数据经设备根虚 submitFrame 交回设备，
// 官邸转自家处理管线——本层不 include HfnlProcessor。

// ============================================================
// RUNManager — 单/多轴采集 + 设备独立测试 的协程编排
//
// 持有 ptz_ / daq_ 两台设备（各自是 Device<H,T> 子类——锁骨架在非模板 DeviceBase
// 里，状态机在 Device<H,T>）。RUNManager 不再继承一个"管两台设备的大管理器"，而是
// 把锁操作打到具体设备上：ptz_.tryLock / daq_.submitTask / …。
// 这里只写"协程怎么编排"——拿到的 DAQ 成果经设备根虚 submitFrame 交回设备（连同出处
// 元数据），本层对处理器零认知。
//
// 一模块一锁（占用的设备由模块决定，锁只有一把）：本层只剩**采集 RUN**——一把锁授权
// GMB + DAQ + sleep 三台。设备自测试协程已迁出（DAQDock 采集测试 / GMBDock 云台
// 测试），标定指向在 RUNDock：各持有者自持 DeviceCoro 槽 + Locker 拿锁（DeviceCoro 已出栈
// 为设备栈调用面），跨持有者互斥由设备锁天然保证（占用即对方 start 失败弹消息），隔离仍是
// 编译期事实（协程槽物理分居各持有者）。设备实体归本层拥有，经非 const ptz()/daq() 出借引用。
//
// ============================================================
// "运行模块" = start + stop + 协程体（锁是协程内 per-run，不再是成员）
// ============================================================
//   · start  函数：只判协程槽空闲，启协程（new 锁 / 拿锁 / 报错 / 收尾全在协程内）
//   · stop   函数：调本模块协程的 DeviceCoro::cancel()——直接 poke promise.cancel
//                  唤醒当前挂起的等待器取消（空闲 / 已结束协程自动 no-op）
//   · 协程体：     acquire 阶段 Locker 现场 new 锁 + 逐台 tryLock；出口 ~Locker
//                  releaseLock 并销毁锁
//   此模式同样适用于模块 / Dock 的自持协程（它们照抄这三件套）。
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
    // 帧处理器 / 图表不由本层拥有：它们是型号知识（哪张卡出什么谱、画什么图），由型号官邸
    // （HfnlDevice）值持有、与设备同生——协程投帧走设备根虚 submitFrame，无观测口无判空。
    explicit RUNManager(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent),
          ptz_(statusBar, this),
          daq_(statusBar, this),
          sleep_(statusBar, this),
          appStatus_(statusBar)
    {
        // 取消两条路殊途同归到 promise.cancel：手动 stop 经 DeviceCoro::cancel 直接 poke；
        // 断联经设备 weak 锁的 requestCancel（promise 首挂时登记，见 enterAwait）。
        // 本 ctor 不 connect 任何按钮——UI 接线全在 AppWindow（上层经 handle()/startAcq 调）。
    }

    ~RUNManager() override = default;

    // ── 设备访问 ──────────────────────────────────────────────
    // const 版：AppWindow / Dock 连断与发指令（handle() 的 const API 即够）。
    // 非 const 版：型号模块 / RUNDock 的自持协程要驱动设备（Locker::tryLock / submitTask
    // 是真突变）。设备实体仍归本层拥有——出借引用，不出借所有权。
    // GMB/DAQ 出借的都是**族基**（SerialDevice& / PcapDevice&——皆 Device<H,T> 别名，族根类
    // 已随"空继承级不留"消亡）：锁 / 等待 / 发送 / submitFrame 走族基；造任务一律经官邸
    //（本层协程用具体成员 ptz_/daq_，Dock 经 sqaf()/hfnl() 具体出借口——工厂全族非虚，
    // 消费拓扑判据）。本层是装配根：成员实例化具体型号 SqafDevice/HfnlDevice，加国耀 =
    // 平行加一台 LidarQDevice 成员 + 出借口。
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }
    [[nodiscard]] SerialDevice &ptz() { return ptz_; }
    [[nodiscard]] PcapDevice &daq() { return daq_; }

    // ── 具体型号出借口（装配根特权）──────────────────────────
    // 国实卡官邸：处理器 / 参数词汇 / 任务工厂是型号资产，族基 PcapDevice& 给不了——
    // AppWindow 挂六图（processor() 取 widget）、DAQDock 参数下发（sendParams）与造任务
    // （makeAcqTask 非虚）经此到达。投帧走 DeviceBase 虚 submitFrame，不经此口。锁/等待/
    // 发送走族基 daq()。加国耀 = 平行加一个出借口（TODO(多卡) 的选卡问题在消费方，不在此口）。
    [[nodiscard]] HfnlDevice &hfnl() { return daq_; }

    // sqaf 云台官邸（对仗 hfnl()）：词汇直发口 send*（预置位/自检/角度回传/查询）与任务
    // 工厂 makeAngle/DirecTask（非虚）是型号资产，族基 SerialDevice& 给不了——GMBDock 电机
    // 指令与测试造任务、RUNDock 标定指向造任务经此到达。锁/等待走族基 ptz()。
    [[nodiscard]] SqafDevice &sqaf() { return ptz_; }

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
        RunPlan plan(zeroPose, worldAzimuths, worldElevation, SqafDevice::kModel); // 云台装配模型由型号官邸持有（「用哪个约定」归设备）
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

    // （设备自测试模块已迁出：DAQ 测试归 DAQDock、云台测试归 GMBDock、标定指向归 RUNDock——
    //   各自持 DeviceCoro 槽经非 const 设备引用驱动，本层只留采集编排。）

private:
    // 云台沉降等待默认（秒）：本模块自持默认值，不经 AppWindow/AppConfig（谁用谁定）。
    static constexpr int kSettleSec = 2;

    // ── 协程任务体（header-only 内联）────────────────────────
    // 返回 DeviceCoro（协程惯用法，自身即返回类型）：movability 在 DeviceCoro 自己身上，
    // 按值灌进下面的协程槽，重赋值即移动赋值（停旧帧 + 接管新帧）。合并后协程已极简，
    // 不再单开 .cpp。

    // 采集（单轴 / 四轴统一）：RunPlan 已把 1 或 4 束算好排好，每束自带 target（云台指令）/ world
    // （真实世界朝向，随 PcapAcqMeta 上任务）/ phase（风廓线角色）；coro 只迭代 plan：逐束 GMB→沉降→数采，
    // 一轮共用 sessionTime。plan 按值入参（startAcq move 入），活过整条协程；标定对象已在 startAcq
    // 用完即弃，coro 不持有它。Locker 现场 new per-run 锁，任何出口 RAII 释放并销毁。
    // 风廓线累积靠每束 phase（First 清旧+起组 / Middle 续 / Last 反演），目标数 <4（单轴）则全 None。
    DeviceCoro runAcqCoro(RunPlan plan, int durationSec, int gapSec, bool save, QString tag)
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
                    ptz_, locker.lock(), ptz_.makeAngleTask(g));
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
                        sleep_, locker.lock(), sleep_.makeSleepTask(gapSec * 1000));
                    if (!gapResult)
                    {
                        appStatus_.showMessage("沉降等待 任务失败 / 采集取消");
                        co_return false;
                    }
                }

                // ③ 数采（任务经官邸工厂来——本层是装配根，daq_ 即具体成员，直接点名）。
                //    参数并入任务：出处元数据创建期一次填齐（beam.world 现取 plan 预算的真实
                //    世界朝向；接机后可改喂云台实测回传角经标定换算——见 SerialResult::curAngles）。
                appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                           .arg(durationSec).arg(save ? "（落盘）" : "（不落盘）"));
                auto daqTask = daq_.makeAcqTask(durationSec,
                    {.save = save, .sessionTime = sessionTime, .tag = tag,
                     .world = beam.world, .phase = beam.phase});
                auto daqResult = co_await TaskAwaiter<PcapDevice>(daq_, locker.lock(), daqTask);
                if (!daqResult)
                {
                    appStatus_.showMessage("采集卡 任务失败 / 采集取消");
                    co_return false;
                }

                // ④ 投帧——成果 + 任务原件（参数在任务上）经设备虚 submitFrame 交回，官邸摘参
                //    盖帧时刻直投自家处理管线（本层对处理器零认知；多卡时驱动哪台就投哪台）。
                daq_.submitFrame(std::move(daqResult), std::move(daqTask));
            }
            // 轮末不再投 nullptr：风廓线由本轮 Last 帧触发，下轮 First 帧清理残留。
        }
    }

    // ── 三台设备（各自 Device<H,T> 子类，自带锁骨架）─────
    // 值成员 + parent=this：QObject 析构时各自先从父链摘除，无双删。
    // sleep_ 只需一个：当前占用模式下只有单轴/多轴扫描用得到它，而它们同一
    // 时刻最多跑一种（DAQ/GMB 测试可与扫描并发，但都不碰 sleep_）。日后若要
    // 多扫描并发各自等待，再多申请几个 SleepDevice 即可——彼此完全独立。
    SqafDevice ptz_;       // sqaf 云台（成员类型 = 具体型号：本层即装配根；对外出借族基引用）
    HfnlDevice daq_;       // 国实卡（同上）
    StdSleepDevice sleep_; // 伪设备：单轴里"云台沉降"的可取消等待（统一 statusBar 构造；唯一造点在本层，工厂非虚直接点名）

    const AppStatusBar &appStatus_;

    // ── 协程槽 ─────────────────────────────────────────────
    // 按值持有 DeviceCoro——start 重赋值（移动赋值）时，DeviceCoro 自己整套停掉旧帧
    // （teardown：cancel → destroy）再接管新帧；默认空槽（h_ 为 null，isReady 真）。锁不是
    // 成员——每次 run 由协程内 Locker 现场 new 一把 per-run 锁，随协程出口而亡（与 Task 对称）。
    // 取消：stop 直接 poke promise.cancel（DeviceCoro::cancel）；断联连坐经设备的 weak 锁 →
    // requestCancel 唤醒登记在那把 per-run 锁上的 promise。设备自测试的槽已随协程迁各型号
    // 模块 / RUNDock——跨持有者互斥由设备锁保证，不需要槽住在同一处。
    DeviceCoro acqCoro_;
};
