#pragma once
#include "Device/DeviceCoro.h"
#include "RUNManager/RunPlan.h" // 世界目标 → 已排序/校验的云台波束序列
#include "Algorithm/SO3.h"      // Actuation（零位标定 / 云台测试角与速度入参）
#include "Device/Serial/sqafGMB/SqafDevice.h" // sqaf 云台官邸（本层是装配根：实例化具体型号，驱动只经族基 SerialDevice&）
#include "Device/Pcap/hfnlDAQ/HfnlDevice.h"   // 国实卡官邸（同上，族基 PcapDevice&）
// 本层（采集编排）对 UI 零认知：不 include 任何 Dock，statusBar 作为"消息口"由上层注入；
// 对处理器与投帧零认知：判齐当场官邸 onRX 就地投自家处理管线，协程只判成败。

// ============================================================
// RUNManager — 单/多轴采集的协程编排。持有 ptz_ / daq_ 两台设备，锁操作打到具体设备上。
//
// 一模块一锁（占用的设备由模块决定，锁只有一把）：本层只剩采集 RUN——一把锁授权 GMB +
// DAQ 两台。设备自测试协程已迁出（DAQDock 采集测试 / GMBDock 云台测试 / RUNDock 标定
// 指向）：各持有者自持 DeviceCoro 槽 + TryLock 试锁，跨持有者互斥由设备锁天然保证。
// 设备实体归本层拥有，出借引用不出借所有权。
//
// "运行模块" = start + stop + 协程体（锁是协程内 per-run，不是成员）：
//   · start：只判协程槽空闲，启协程（拿锁/报错/收尾全在协程内）；
//   · stop：协程槽 reset()——~DeviceCoro 经 cancel_ 唤醒当前挂起的等待器再拆帧；
//   · 协程体：首行 TryLock 试锁（败即 co_return）；放锁 = final_suspend 令牌自杀。
// Dock 的自持协程照抄这三件套。
//
// 中断两路殊途同归 cancel_：手动 stop（槽 reset）+ 设备主动断开（扔锁 → 锁 weak promote
// → cancel_——哪怕在跑的是别的设备 [取消桥]）。超时不是中断源：等待器只如实上报，重来
// 一轮归协程体的局部死循环——设备一直不回话，协程就一直重来；真要放弃只有 stop 或断开
// 两条路。瞬时掉线对上透明（Handle 内部静默重连），重连期的数据断流由这个重来环顶着。
//
// 全部 header-only（协程已极简，差异收进 RunPlan，不单开 .cpp）。
// ============================================================
class RUNManager : public QObject
{
    Q_OBJECT
public:
    // 帧处理器/图表不由本层拥有：它们是型号知识，由型号官邸（HfnlDevice）值持有、与设备
    // 同生。本 ctor 不 connect 任何按钮——UI 接线全在 AppWindow。
    explicit RUNManager(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent),
          ptz_(statusBar, this),
          daq_(statusBar, this),
          appStatus_(statusBar)
    {
    }

    ~RUNManager() override = default;

    // ── 设备访问 ──────────────────────────────────────────────
    // const 版：连断代理 open/close + 官邸 const 直发口。非 const 版：自持协程驱动设备
    // （TryLock / Device::start 是真突变）。出借的都是族基（SerialDevice& / PcapDevice&）：
    // 锁/等待/发送走族基；造规格与投帧一律经官邸。
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }
    [[nodiscard]] SerialDevice &ptz() { return ptz_; }
    [[nodiscard]] PcapDevice &daq() { return daq_; }

    // ── 具体型号出借口（装配根特权）──────────────────────────
    // 处理器/参数词汇是型号资产，族基给不了：AppWindow 挂六图（processor() 取 widget）、
    // DAQDock 参数下发（sendParams）经此到达。加国耀 = 平行加一台成员 + 出借口。
    [[nodiscard]] HfnlDevice &hfnl() { return daq_; }

    // sqaf 云台官邸（对仗 hfnl()）：词汇直发口 send*（预置位/自检/角度回传/查询）是型号
    // 资产——GMBDock 电机指令经此到达。
    [[nodiscard]] SqafDevice &sqaf() { return ptz_; }

    // ╔══ 模块一：采集 RUN（单轴 / 四轴统一）════════════════╗
    // 单轴与四轴只差"几个世界目标"，差异整个收进 RunPlan：借零位标定把 1 或 4 个世界目标
    // 换算成云台指令（已按水平角升序、校验过俯仰范围）。协程体只管"逐个目标 GMB→沉降→
    // 数采、一轮共用 sessionTime"。
    // start 只判两件事：协程槽空闲（占着即正在跑，幂等返回）+ 计划有效（俯仰越界则拒绝）。
    // tag 入参分采集页落盘指纹。
    bool startAcq(Actuation zeroPose, QVector<double> worldAzimuths, double worldElevation,
                  int durationSec, QString tag)
    {
        if (acqCoro_ && !acqCoro_->done())
        {
            appStatus_.showMessage("采集正在进行中");
            return false;
        }
        RunPlan plan(zeroPose, worldAzimuths, worldElevation, SqafDevice::kModel); // 装配模型由型号官邸持有（「用哪个约定」归设备）
        if (!plan.valid())
        {
            appStatus_.showMessage("目标经站点标定换算后超出云台关节作动范围，已拒绝采集");
            return false;
        }
        // gapSec（云台沉降等待）用本模块自持默认；save 暂固定 true。裸 new 刻意：
        // make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        acqCoro_.reset(new DeviceCoro(runAcqCoro(std::move(plan), durationSec,
                                                 kSettleSec, /*save=*/true, std::move(tag))));
        return true;
    }

    void stopAcq()
    {
        // 不碰设备：槽 reset——~DeviceCoro 经 cancel_ 唤醒当前挂起的等待器，由它给在跑的
        // 那台设备下 stop → 协程恢复拿空帧 → co_return → final_suspend 放锁。
        acqCoro_.reset();
        appStatus_.showMessage("采集已停止");
    }

private:
    // 云台沉降等待默认（秒）：本模块自持默认值（谁用谁定）。
    static constexpr int kSettleSec = 2;

    // 采集协程（单轴 / 四轴统一）：RunPlan 已把 1 或 4 束算好排好，每束自带 target（云台
    // 指令）/ world（真实世界朝向，随 PcapAcqMeta 上任务）/ phase（风廓线角色——First 清旧
    // + 起组 / Middle 续 / Last 反演；目标数 <4 则全 None）。plan 按值入参（startAcq move
    // 入），活过整条协程。
    DeviceCoro runAcqCoro(RunPlan plan, int durationSec, int gapSec, bool save, QString tag)
    {
        if (!co_await TryLock{ptz_, daq_}) // 败了自觉退出；锁段 = 剩余整条协程，放锁 = final_suspend 令牌自杀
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
                // ① 云台到位（局部死循环即原来的看门狗：超时 = 原样重来一轮）
                appStatus_.showMessage(QString("云台 前往目标 (%1°, %2°)...")
                                           .arg(g[0], 0, 'f', 2).arg(g[1], 0, 'f', 2));
                while (true)
                {
                    const RunResult r = co_await RunAwaiter<SerialDevice>(
                        ptz_, SerialMoveMeta{.value = g}); // g 不可 move：重来一轮要原样再发
                    if (r.status == WaitStatus::Timeout)
                    {
                        appStatus_.showMessage("云台 未在预期内到位，重发指向命令...");
                        continue;
                    }
                    if (r.status != WaitStatus::Ready)
                    {
                        appStatus_.showMessage("云台 任务失败 / 设备断开 / 采集取消");
                        co_return false;
                    }
                    break;
                }

                // ② 沉降等待（可取消——打断路径与 RunAwaiter 同源，cancel_ 殊途同归）：
                //    睡满即 SleepAwaiter 的表到点 = Timeout，唯 Aborted 是被打断。
                if (gapSec > 0)
                {
                    appStatus_.showMessage(QString("沉降等待 (%1 秒)...").arg(gapSec));
                    if (co_await SleepAwaiter(gapSec * 1000) == WaitStatus::Aborted)
                    {
                        appStatus_.showMessage("沉降等待被取消");
                        co_return false;
                    }
                }

                // ③ 数采：规格是一次采集的唯一事实源——命令/停机/超时时限都从它现场衍生；
                //    帧的处理/保存在判齐当场就地直投，本层零认知只判成败。beam.world 现取
                //    plan 预算的真实世界朝向；接机后可改喂云台实测回传角经标定换算——实测
                //    滑窗在官邸 SqafDevice::angle_（GMB 到位交付的帧即滑窗快照，届时开口消费）。
                appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                           .arg(durationSec).arg(save ? "（落盘）" : "（不落盘）"));
                while (true)
                {
                    const RunResult r = co_await RunAwaiter<PcapDevice>(
                        daq_,
                        PcapAcqMeta{.durationSec = durationSec, .save = save,
                                    .sessionTime = sessionTime, .tag = tag,
                                    .world = beam.world, .phase = beam.phase});
                    if (r.status == WaitStatus::Timeout)
                    {
                        appStatus_.showMessage("采集卡 未在预期内收齐，重新采集...");
                        continue;
                    }
                    if (r.status != WaitStatus::Ready)
                    {
                        appStatus_.showMessage("采集卡 任务失败 / 设备断开 / 采集取消");
                        co_return false;
                    }
                    break;
                }
            }
            // 轮末不再投 nullptr：风廓线由本轮 Last 帧触发，下轮 First 帧清理残留。
        }
    }

    // ── 两台设备（值成员 + parent=this：QObject 析构时各自先从父链摘除，无双删）─────
    SqafDevice ptz_; // sqaf 云台（成员类型 = 具体型号：本层即装配根；对外出借族基引用）
    HfnlDevice daq_; // 国实卡（同上）

    const AppStatusBar &appStatus_;

    // ── 协程槽（unique_ptr 包装：start reset(new …) / 停车 reset() / 空闲 = !槽 || done，
    //    判空归消费端）。锁不是成员——per-run 锁由 promise 出生自造，随协程帧亡。
    //    声明最末 → 最先析构：~DeviceCoro 收协程时设备成员都还活着。──
    std::unique_ptr<DeviceCoro> acqCoro_;
};
