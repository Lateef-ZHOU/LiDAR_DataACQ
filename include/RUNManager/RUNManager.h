#pragma once
#include "Device/DeviceCoro.h"
#include "RUNManager/RunPlan.h"   // 世界目标 → 已排序/校验的云台波束序列
#include "Algorithm/SO3.h"   // Actuation（零位标定 / 云台测试角与速度入参）
#include "Device/Serial/sqafGMB/SqafDevice.h" // sqaf 云台官邸（本层是装配根：实例化具体型号，驱动只经族基 SerialDevice&；族根栈随其 include 而来）
#include "Device/Pcap/hfnlDAQ/HfnlDevice.h" // 国实卡官邸（同上，族基 PcapDevice&）
// （原第三 include StdSleepDevice.h 已随 Sleep 伪设备整族退役 [二十四裁]——沉降等待改
//   SleepAwaiter，随 DeviceCoro.h 而来。）
// 本层（采集编排）对 UI 零认知：不 include 任何 Dock。statusBar 作为"消息口"由上层注入。
// 对处理器与投帧一并零认知：判齐当场官邸 onRX 就地投自家处理管线——本层不 include
// HfnlProcessor，协程只判成败。

// ============================================================
// RUNManager — 单/多轴采集 + 设备独立测试 的协程编排
//
// 持有 ptz_ / daq_ 两台设备（各自是 Device<H,C> 子类——锁骨架在非模板 DeviceBase
// 里，状态机在 Device<H,C>）。RUNManager 不再继承一个"管两台设备的大管理器"，而是
// 把锁操作打到具体设备上：ptz_.tryLock / daq_.start / …。
// 这里只写"协程怎么编排"——DAQ 成果的处理/保存由官邸 onRX 判齐当场就地投出，本层对
// 处理器零认知。
//
// 一模块一锁（占用的设备由模块决定，锁只有一把）：本层只剩**采集 RUN**——一把锁授权
// GMB + DAQ 两台（沉降等待已非设备——SleepAwaiter 无锁参与）。设备自测试协程已迁出（DAQDock 采集测试 / GMBDock 云台
// 测试），标定指向在 RUNDock：各持有者自持 DeviceCoro 槽 + TryLock 试锁（DeviceCoro 已出栈
// 为设备栈调用面），跨持有者互斥由设备锁天然保证（占用即对方 start 失败弹消息），隔离仍是
// 编译期事实（协程槽物理分居各持有者）。设备实体归本层拥有，经非 const ptz()/daq() 出借引用。
//
// ============================================================
// "运行模块" = start + stop + 协程体（锁是协程内 per-run，不再是成员）
// ============================================================
//   · start  函数：只判协程槽空闲，启协程（拿锁 / 报错 / 收尾全在协程内——锁由 promise
//                  出生自造 [二十六裁]）
//   · stop   函数：协程槽 reset()——~DeviceCoro 经 promise 的取消闭包 cancel_ 唤醒当前
//                  挂起的等待器再拆帧（空槽 no-op、已结束帧 cancel 打空只拆帧）
//   · 协程体：     首行 TryLock 递设备名单给 promise 锁务幕僚试锁（败即 co_return）；释放
//                  双点 = final_suspend 早放 + ~promise 幕僚 RAII 兜底 [三十/三十一裁]
//   此模式同样适用于模块 / Dock 的自持协程（它们照抄这三件套）。
//
// 中断信号路径（两种触发）：
//   · 手动 stop → 本模块 Coro_.reset()（~DeviceCoro）→ promise 取消闭包 cancel_ → 排空登记
//     值槽 finishAwait_（等待器族根启动成功后装入，打回等待器 onCanceled——单设备版 =
//     (*rs)({}) 空帧即取消 [三十八裁：设备零参与]）→ 协程恢复 → co_return → final_suspend
//     放锁（放锁钩子顺发停机命令）；等待器亡 → rs 亡 → 设备弱桩过期即 idle。
//   · **设备主动断开** → 该设备扔锁（收 run 已随"取消 = 析构"免）→ 锁 weak promote → cancel_（同上收场）
//     ——**哪怕在跑的是别的设备**（取消桥的新形态，见 DeviceBase 的 DeviceLock 注）。
//   **看门狗不再是中断源**（2026-07-17）：到点 = **同 meta 重发命令 + 重新起表**，run 不收
//   ——重试权从本协程体回到了设备层。推论：**设备一直不回话，协程就一直等**（用户有意：
//   "看门狗就是为了超时重发，而不是超时失败"）；真要放弃只有手动 stop 或设备断开两条路。
//   瞬时掉线仍对上透明（Handle 内部静默重连、不发 connectionChanged），重连期的数据断流
//   由重发节拍顶着。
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
    // （HfnlDevice）值持有、与设备同生——投帧由官邸 onRX 判齐当场就地打通，无观测口无判空。
    explicit RUNManager(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent),
          ptz_(statusBar, this),
          daq_(statusBar, this),
          appStatus_(statusBar)
    {
        // 取消两条路殊途同归到 promise 的 cancel_ 闭包：手动 stop 经协程槽 reset（~DeviceCoro）；
        // **设备主动断开时自己扔锁** → 锁 weak promote → cancel_（锁由 promise 出生自造、回调
        // 焊死 [二十六裁]）。
        // 本 ctor 不 connect 任何按钮——UI 接线全在 AppWindow（上层经 open/close/startAcq 调）。
    }

    ~RUNManager() override = default;

    // ── 设备访问 ──────────────────────────────────────────────
    // const 版：AppWindow / Dock 连断（open/close 代理）+ 发指令（官邸 const 直发口）+ 接
    // handle() 的 connectionChanged 装饰信号——全是 const API。
    // 非 const 版：型号模块 / RUNDock 的自持协程要驱动设备（TryLock 试锁 / Device::start
    // 是真突变）。设备实体仍归本层拥有——出借引用，不出借所有权。
    // GMB/DAQ 出借的都是**族基**（SerialDevice& / PcapDevice&——皆 Device<H,C> 别名，族根类
    // 已随"空继承级不留"消亡）：锁 / 等待 / 发送走族基；造规格与投帧一律经官邸
    //（本层协程用具体成员 ptz_/daq_，Dock 经 sqaf()/hfnl() 具体出借口——工厂全族非虚，
    // 消费拓扑判据）。本层是装配根：成员实例化具体型号 SqafDevice/HfnlDevice，加国耀 =
    // 平行加一台 LidarQDevice 成员 + 出借口。
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }
    [[nodiscard]] SerialDevice &ptz() { return ptz_; }
    [[nodiscard]] PcapDevice &daq() { return daq_; }

    // ── 具体型号出借口（装配根特权）──────────────────────────
    // 国实卡官邸：处理器 / 参数词汇是型号资产，族基 PcapDevice& 给不了——
    // AppWindow 挂六图（processor() 取 widget）、DAQDock 参数下发（sendParams）经此到达。
    // 锁/等待/发送与 co_await（meta 拉模式，投帧由官邸 onRX 就地打通）
    // 走族基 daq()。加国耀 = 平行加一个出借口（TODO(多卡) 的选卡问题在消费方，不在此口）。
    [[nodiscard]] HfnlDevice &hfnl() { return daq_; }

    // sqaf 云台官邸（对仗 hfnl()）：词汇直发口 send*（预置位/自检/角度回传/查询）是型号
    // 资产，族基 SerialDevice& 给不了——GMBDock 电机指令经此到达。锁/等待与 co_await
    // （SerialMoveMeta 拉模式）走族基 ptz()。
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
        if (acqCoro_ && !acqCoro_->done())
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
        // gapSec（云台沉降等待）用本模块自持默认；save 暂固定 true。裸 new 是刻意的：
        // make_unique 走转发必索 move（DeviceCoro 不可动），同类型 prvalue 进 new 表达式
        // 直构堆对象（保证省略）——见 DeviceCoro 类注 [二十八裁]。
        acqCoro_.reset(new DeviceCoro(runAcqCoro(std::move(plan), durationSec,
                                                 kSettleSec, /*save=*/true, std::move(tag))));
        return true;
    }

    void stopAcq()
    {
        // 不碰设备：槽 reset——~DeviceCoro 经 promise 取消闭包 cancel_ 唤醒当前挂起的等待
        // 器，由它给在跑的那台设备下 stop → 协程恢复拿 null → co_return → final_suspend 释放锁；
        // 随即帧毁 promise 亡（停止协程即释放 promise；空槽自动 no-op [二十八裁]）。
        acqCoro_.reset();
        appStatus_.showMessage("采集已停止");
    }

    // （设备自测试模块已迁出：DAQ 测试归 DAQDock、云台测试归 GMBDock、标定指向归 RUNDock——
    //   各自持 DeviceCoro 槽经非 const 设备引用驱动，本层只留采集编排。）

private:
    // 云台沉降等待默认（秒）：本模块自持默认值，不经 AppWindow/AppConfig（谁用谁定）。
    static constexpr int kSettleSec = 2;

    // ── 协程任务体（header-only 内联）────────────────────────
    // 返回 DeviceCoro（协程惯用法，自身即返回类型）：不可拷不可动 [二十八裁]——
    // get_return_object 的 prvalue 保证省略直达 new 表达式、进 unique_ptr 槽。
    // 合并后协程已极简，不再单开 .cpp。

    // 采集（单轴 / 四轴统一）：RunPlan 已把 1 或 4 束算好排好，每束自带 target（云台指令）/ world
    // （真实世界朝向，随 PcapAcqMeta 上任务）/ phase（风廓线角色）；coro 只迭代 plan：逐束 GMB→沉降→数采，
    // 一轮共用 sessionTime。plan 按值入参（startAcq move 入），活过整条协程；标定对象已在 startAcq
    // 用完即弃，coro 不持有它。per-run 锁由 promise 出生自造，TryLock 试锁；释放双点 =
    // final_suspend 早放 + ~promise 幕僚 RAII 兜底。
    // 风廓线累积靠每束 phase（First 清旧+起组 / Middle 续 / Last 反演），目标数 <4（单轴）则全 None。
    DeviceCoro runAcqCoro(RunPlan plan, int durationSec, int gapSec, bool save, QString tag)
    {
        if (!co_await TryLock{ptz_, daq_}) // 败了自觉退出；锁段 = 剩余整条协程，final_suspend 早放 + ~promise 幕僚兜底（三十/三十一裁）
        {
            appStatus_.showMessage("云台 / 采集卡 已被占用或 设备 未连接");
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
                auto ptzResult = co_await RunAwaiter<SerialDevice>(
                    ptz_, SerialMoveMeta{.value = g});
                // 空帧 = 取消 / 设备断开 / 命令根本没发出去（onPreStart 返 false ⇒ start 不上架）。
                // **不含"超时"**——看门狗改作重发后，超时不再产出空成果（见类注中断信号路径）。
                if (ptzResult.isEmpty())
                {
                    appStatus_.showMessage("云台 任务失败 / 设备断开 / 采集取消");
                    co_return false;
                }

                // ② 沉降等待（可取消——二十四裁：Sleep 伪设备退役，SleepAwaiter [QTimer 双
                //    lambda] 继任；打断路径仍与 RunAwaiter 同槽——promise 的 cancel_ 殊途同归）
                if (gapSec > 0)
                {
                    appStatus_.showMessage(QString("沉降等待 (%1 秒)...").arg(gapSec));
                    if (!co_await SleepAwaiter(gapSec * 1000))
                    {
                        appStatus_.showMessage("沉降等待被取消");
                        co_return false;
                    }
                }

                // ③ 数采：meta 是一次采集的唯一事实源（协程创建期填齐）——命令/停机命令/
                //    看门狗由设备层的两钩子 onPreStart / onPostStop 从官邸公开 build 口就地
                //    衍生并下发（四十续回迁——主动知识住设备编排层）；帧的处理/保存由官邸
                //    onRX 判齐当场盖帧时刻直投自家
                //    处理管线，本层对处理器与投帧一并零认知，协程只判成败。beam.world 现取 plan 预算的真实
                //    世界朝向；接机后可改喂云台实测回传角经标定换算——实测滑窗在官邸
                //    SqafDevice::angle_（GMB 到位交付的帧即滑窗快照，届时开口消费）。
                appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                           .arg(durationSec).arg(save ? "（落盘）" : "（不落盘）"));
                auto daqResult = co_await RunAwaiter<PcapDevice>(
                    daq_,
                    PcapAcqMeta{.durationSec = durationSec, .save = save,
                                .sessionTime = sessionTime, .tag = tag,
                                .world = beam.world, .phase = beam.phase});
                if (daqResult.isEmpty())
                {
                    appStatus_.showMessage("采集卡 任务失败 / 设备断开 / 采集取消");
                    co_return false;
                }
            }
            // 轮末不再投 nullptr：风廓线由本轮 Last 帧触发，下轮 First 帧清理残留。
        }
    }

    // ── 两台设备（各自 Device<H,T> 子类，自带锁骨架）─────
    // 值成员 + parent=this：QObject 析构时各自先从父链摘除，无双删。
    // （原第三台 StdSleepDevice sleep_ 已随 Sleep 伪设备整族退役 [二十四裁]——沉降等待改
    //   SleepAwaiter：QTimer 双 lambda 就地伺候本协程，无设备无锁参与，天然 per-协程并发。）
    SqafDevice ptz_;       // sqaf 云台（成员类型 = 具体型号：本层即装配根；对外出借族基引用）
    HfnlDevice daq_;       // 国实卡（同上）

    const AppStatusBar &appStatus_;

    // ── 协程槽 ─────────────────────────────────────────────
    // unique_ptr 包装持有 [二十八裁]：DeviceCoro 不可拷不可动、五件只手写析构——空/换/停的
    // 槽语义全在包装上（start reset(new …) 同类型 prvalue 直构保证省略、停车 reset()、空闲
    // 判定 = !槽 || done，判空归消费端）。锁不是成员——per-run 锁由 promise 出生自造
    // [二十六裁]，随协程帧亡。取消：stop reset 经 ~DeviceCoro 打 cancel_；断联连坐经设备的
    // releaseLock → 锁 weak promote → cancel_。设备自测试的槽已随协程迁各型号
    // 模块 / RUNDock——跨持有者互斥由设备锁保证，不需要槽住在同一处。
    std::unique_ptr<DeviceCoro> acqCoro_;
};
