#pragma once
#include <QByteArray>
#include <QtEndian>
#include <QtGlobal>
#include "Algorithm/SO3.h"                   // PanTiltModel（装配模型 kModel）
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/GMBDevice.h"             // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/mcztGMB/McztConfig.h"  // 型号夹宪法
#include "Device/mcztGMB/McztRunSide.h" // 运行侧：运动参数 + 成帧 + 收集器 + 规格
#include "Widgets/AppStatusBar.h" // 常态灶直刷实时角度（const 信号，跨线程安全）

// ============================================================
// McztDevice.h — MCZT46 电机云台型号夹的**官邸**（运行侧住 McztRunSide.h，词典住
// McztVocab.h）。以太/IP/UDP 信封归 PcapHandle，MCZT 自己那层帧（EB90 / 累加和 / 146F）
// 整本归本夹。
//
// **同一套连接机制上的第二类设备**：hfnlDAQ / lidarqDAQ 是采集卡，本夹是云台，三者共用
// PcapHandle。正因为它，采集卡的共同语言（AcqSaver）不能挂在连接层上——**连接方式与设备族
// 是两根轴**（详见 Device/DeviceBase/PcapHandle.h 文件尾注）。
// ============================================================

// ============================================================
// McztDevice — MCZT46 云台设备子类：子夹最高长官（职责对齐 SqafDevice）。补四件：
//   ① **斗出口族 make***：创建权归官邸（官邸模式）。直接返回收集器，调用面遂不必先造 meta
//      再转一道手：`co_await RunAwaiter{gmb, gmb.order(gmb.makePosition(...))}`。这些是**型号
//      专有下单**（扇扫 / 循环族口装不下），认型号是正当的；两轴定位另有族口 moveTo。
//      通用口 makeCollector(meta) 留着，供编排层拼非常规组合（比如一轴定位一轴扇扫）。
//   ② 词汇直发口 send*（告警复位 / 标零）——这两条不是"运动"，没有到位可判，不该走 run；
//      对仗 SqafDevice::sendPresetting 那一族。
//   ③ 常态灶 onStream：200Hz 自动上报**不因有没有 run 而中断**，实时角度直刷状态栏。
//   ④ 装配模型 kModel（作动范围取协议量程——本协议自己写死了行程，不另立常量）。
// ============================================================
class McztDevice final : public GMBDevice<PcapHandle, McztCollector>
{
    Q_OBJECT

public:
    using GMBDevice::GMBDevice;
    // 装配模型（族层算 solve 用；2026-09-11 随族口收缩降为私有可变点）。
    [[nodiscard]] const GimbalModel &model() const override { return kModel; }


    // 云台族口之一（另一口 makeMoveCollector 在私有段）：装配模型，编排层算逆运动学要它。


    // 云台装配模型（「用哪个约定」的唯一落点，同 SqafDevice::kModel）：轴向/符号由
    // PanTiltModel 固定（pan 绕 -ẑ、tilt 绕 x̂，ENU），作动范围取**协议量程**——MCZT 的协议
    // 自己就写死了行程上下限，不像 Pelco-D 要另立常量。
    static const PanTiltModel kModel;

    // ── 规格出口族（都是 makeCollector 的调用者，不另开通路）────────────────────────
    // 通用口：编排层要拼非常规组合（一轴定位、另一轴扇扫）时用它。
    [[nodiscard]] std::shared_ptr<McztCollector> makeCollector(McztMoveMeta meta) const
    {
        return std::make_shared<McztCollector>(std::move(meta));
    }

    // 两轴同时定位——最常用的一条（对仗 sqaf 的"角度到位"）。
    [[nodiscard]] std::shared_ptr<McztCollector> makePosition(const double panDeg, const double panSpeed,
                                        const double tiltDeg, const double tiltSpeed) const
    {
        return makeCollector({.panMode = McztVocab::AxisCmd::Position, .panStart = panDeg, .panSpeed = panSpeed,
                         .tiltMode = McztVocab::AxisCmd::Position, .tiltStart = tiltDeg,
                         .tiltSpeed = tiltSpeed});
    }

    // 两轴同时扇扫：**没有停止条件**，只能被取消（协程体自行决定何时撤单）。
    [[nodiscard]] std::shared_ptr<McztCollector> makeScan(const double panStart, const double panEnd, const double panSpeed,
                                    const double tiltStart, const double tiltEnd,
                                    const double tiltSpeed) const
    {
        return makeCollector({.panMode = McztVocab::AxisCmd::Scan, .panStart = panStart, .panEnd = panEnd,
                         .panSpeed = panSpeed, .tiltMode = McztVocab::AxisCmd::Scan,
                         .tiltStart = tiltStart, .tiltEnd = tiltEnd, .tiltSpeed = tiltSpeed});
    }

    // 方位循环（一直转圈）：俯仰不写 → 保持 Hold，不被本帧干预。同样**没有停止条件**。
    // 俯仰轴没有这一档（协议 00 位留空），故本口只有方位版。
    [[nodiscard]] std::shared_ptr<McztCollector> makePanRotate(const double panSpeed) const
    {
        return makeCollector({.panMode = McztVocab::AxisCmd::Rotate, .panSpeed = panSpeed});
    }

    // 两轴同时停止。作为一次 run：收满"两轴速度归零"即判到位。
    [[nodiscard]] std::shared_ptr<McztCollector> makeStop() const
    {
        return makeCollector({.panMode = McztVocab::AxisCmd::Stop, .tiltMode = McztVocab::AxisCmd::Stop});
    }

    // ── 词汇直发口（不进 run：这两条不是运动，没有"到位"可判）──────────────────
    // 走模板层 send 不直连 handle：本层 TX 政策管本层发出的一切（同 SqafDevice 的理由）。
    bool sendClearAlarm() const
    {
        return send({buildFrame({.panMode = McztVocab::AxisCmd::ClearAlarm,
                                 .tiltMode = McztVocab::AxisCmd::ClearAlarm})});
    }
    bool sendSetZero() const
    {
        return send({buildFrame({.panMode = McztVocab::AxisCmd::SetZero,
                                 .tiltMode = McztVocab::AxisCmd::SetZero})});
    }

private:
    // 云台族口之二（NVI 可变点）：照目标造一只斗。**速度取本夹宪法默认值**——族口只给目标，
    // 因为 sqaf 的角度定位压根没有速度字段，带上它就有一族成员填不出（族级验收条件）。
    // 要指定速度，走本官邸的具名口 makePosition，那条路认型号，是正当的。
    [[nodiscard]] std::shared_ptr<McztCollector> makeMoveCollector(const Actuation &target) const override
    {
        return makePosition(target[0], McztConfig::panSpeedDefault, target[1],
                            McztConfig::tiltSpeedDefault);
    }

    // [worker] 常态灶（模板层 onStream 虚口的本型号落地）：**实时角度回显**。
    // 本云台 200Hz 自动上报，**不因有没有 run 而中断**——实时刷新的需求是实打实的，不该只在
    // 采集期间才有（这条纪律由 sqafGMB 那轮立下：SqafCollector 并不总是存在，回显不能挂在它
    // 身上）。故与收集器**开双灶**：本灶只取角度刷状态栏，判到位那灶在 McztCollector 里。
    // 校验重做一遍而不复用收集器：两灶各自独立，本灶在无 run 时也要工作。
    void onStream(const QByteArray &raw) override
    {
        using namespace McztVocab;
        if (raw.size() != UpSize)
            return; // 长度不对：不刷
        const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
        if (p[0] != HeadHi || p[1] != HeadLo || p[UpTailOff] != TailHi || p[UpTailOff + 1] != TailLo)
            return; // 帧头/帧尾不对：不刷
        if (p[UpChecksumOff] != checksum(p + UpStatusOff, p + UpChecksumOff))
            return; // 累加和不符：不刷
        live_[0] = Code2PanAngle(qFromBigEndian<quint32>(p + UpPanAngleOff));
        live_[1] = Code2TiltAngle(qFromBigEndian<qint32>(p + UpTiltAngleOff));
        statusBar_.setGMBReceiveStatus({live_[0], live_[1]}); // const 信号，跨线程队列派发
    }

    // [仅 worker] 常态灶自己的两长缓冲（判到位那灶的实测量在斗里，两灶各持各的）。
    double live_[2] = {};
};

// 作动范围直取协议量程：MCZT 的协议写死了行程（方位 0~360°、俯仰 -2~+92°），那既是协议
// 事实也是这台云台的物理事实，不另开第二本账（对照 SqafConfig 要单列，因 Pelco-D 不编码行程）。
inline const PanTiltModel McztDevice::kModel{McztVocab::PanAngleMin, McztVocab::PanAngleMax,
                                            McztVocab::TiltAngleMin, McztVocab::TiltAngleMax};
