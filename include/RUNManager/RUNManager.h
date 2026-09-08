#pragma once
#include "Device/DeviceBase/DeviceCoro.h"
#include "RUNManager/RunPlan.h" // 世界目标 → 已排序/校验的云台波束序列
#include "Algorithm/SO3.h"      // Actuation（零位标定 / 云台测试角与速度入参）
#include "Device/Acq/AcqSaver.h" // sessionDir（落盘目录由本层算好交 consume）
#include "Device/GMBCollector.h" // 云台族收集器（取实测朝向喂风廓线）
#include "Device/sqafGMB/SqafDevice.h" // sqaf 云台官邸（本层是装配根：实例化具体型号并出借之——族根别名已退役）
#include "Device/hfnlDAQ/HfnlDevice.h"   // 国实卡官邸（同上）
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
    // （TryLock / Device::start 是真突变）。
    // **出借的是具体官邸**（原族基 SerialDevice& / PcapDevice& 已随族根别名退役）：模板层按
    // 型号规格参数化后，run 不可能经族基启动（族基 SpecType 只能是族级的，值持有即切片）。
    // 型号知识仍不外泄——调用面只说意图，经官邸的 makeCollector / send* / processor() 打包。
    // 原 hfnl() / sqaf() 遂与本对撞名，已并入：加国耀 = 平行加一台成员 + 一对出借口。
    [[nodiscard]] const SqafDevice &ptz() const { return ptz_; }
    [[nodiscard]] const HfnlDevice &daq() const { return daq_; }
    [[nodiscard]] SqafDevice &ptz() { return ptz_; }
    [[nodiscard]] HfnlDevice &daq() { return daq_; }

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
    // 指令）/ world（真实世界朝向，随规格上任务）/ phase（风廓线角色——First 清旧
    // + 起组 / Middle 续 / Last 反演；目标数 <4 则全 None）。plan 按值入参（startAcq move
    // 入），活过整条协程。
    DeviceCoro runAcqCoro(RunPlan plan, int durationSec, int gapSec, bool save, QString tag)
    {
        if (!co_await TryLock{ptz_, daq_}) // 败了自觉退出；锁段 = 剩余整条协程，放锁 = final_suspend 令牌自杀
        {
            appStatus_.showMessage("云台 / 采集卡 已被占用或 设备 未连接");
            co_return false;
        }

        const auto lock = co_await CurrentLock{}; // consume 是直呼，要出示本帧令牌
        // 一组风廓线要 4 束：目标数不足就整轮不发同步位（反演本就要 N≥4）。
        const bool profiles = plan.size() >= 4;
        while (true)
        {
            const QDateTime sessionTime = QDateTime::currentDateTime(); // 一组共用一个会话目录
            int i = 0;
            for (const RunPlan::Beam &beam : plan) // plan 自迭代：每束自带 {target}
            {
                const Actuation g = beam.target; // {[0]=水平角, [1]=俯仰角}
                // ① 云台到位（局部死循环即原来的看门狗：超时 = 原样重来一轮）
                appStatus_.showMessage(QString("云台 前往目标 (%1°, %2°)...")
                                           .arg(g[0], 0, 'f', 2).arg(g[1], 0, 'f', 2));
                // 超时不出协程：看门狗在 Device 内换斗重发（重试是设备内政），故此处无重试
                // 环——co_await 回来只有两种结局：到位，或被打断（用户停 / 断联）。
                // g 不可 move：看门狗重发要原样再取。
                const auto moved = co_await RunAwaiter{ptz_, ptz_.moveTo(g)};
                if (!moved)
                {
                    appStatus_.showMessage("云台 任务失败 / 设备断开 / 采集取消");
                    co_return false;
                }

                // ② 沉降等待（可取消——打断路径与 RunAwaiter 同源，cancel_ 殊途同归）：
                //    睡满 = true，被打断 = false（出生态即 false）。
                if (gapSec > 0)
                {
                    appStatus_.showMessage(QString("沉降等待 (%1 秒)...").arg(gapSec));
                    if (!co_await SleepAwaiter(gapSec * 1000)) // falsy = 没睡满 = 被打断
                    {
                        appStatus_.showMessage("沉降等待被取消");
                        co_return false;
                    }
                }

                // ③ 数采 + 消费：**两只斗在本层会合**——本帧指向世界的哪个方向，答案在云台的
                //    斗里（moved[0] 的 measured()），不在采集卡的斗里。从前它经采集卡的 meta
                //    传，是错层，也正是 ProfilePhase 一族被摘掉的病根。
                appStatus_.showMessage(QString("开始采集 (%1 秒)%2...")
                                           .arg(durationSec).arg(save ? "（落盘）" : "（不落盘）"));
                daq_.setDurationSec(durationSec);
                const auto framed = co_await RunAwaiter{daq_, daq_.acquire()};
                if (!framed)
                {
                    appStatus_.showMessage("采集卡 任务失败 / 设备断开 / 采集取消");
                    co_return false;
                }
                // 同步位打在**本轮末束**上：一轮 = 一组，环长 4 恰好被本轮 4 束填满（首个同步
                // 位落在第 4 次写入，故环里不可能残留上一轮的束——不变量见处理器的环注）。
                const bool sync = profiles && (++i == plan.size());
                daq_.consume(lock, framed[0],
                             std::dynamic_pointer_cast<const GMBCollector>(moved[0]), save,
                             AcqSaver::sessionDir(sessionTime, tag), sync);
            }
            // 轮末无需收尾：同步位已随末束发出，环靠定长回绕自覆盖，不必清空。
        }
    }

    // ── 两台设备（值成员 + parent=this：QObject 析构时各自先从父链摘除，无双删）─────
    SqafDevice ptz_; // sqaf 云台（成员类型 = 具体型号：本层即装配根，出借的也是它）
    HfnlDevice daq_; // 国实卡（同上）

    const AppStatusBar &appStatus_;

    // ── 协程槽（unique_ptr 包装：start reset(new …) / 停车 reset() / 空闲 = !槽 || done，
    //    判空归消费端）。锁不是成员——per-run 锁由 promise 出生自造，随协程帧亡。
    //    声明最末 → 最先析构：~DeviceCoro 收协程时设备成员都还活着。──
    std::unique_ptr<DeviceCoro> acqCoro_;
};
