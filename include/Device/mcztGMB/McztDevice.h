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
// McztDevice — MCZT46 云台设备子类：子夹最高长官（职责对齐 SqafDevice）。补三件：
//   ① 族口落地 makeMoveCollector：照作动量造一只两轴定位斗，速度取本夹宪法默认值。
//      **这是本官邸目前唯一的下单口**。
//   ② 常态灶 onStream：200Hz 自动上报**不因有没有 run 而中断**，实时角度直刷状态栏。
//   ③ 装配模型 kModel（作动范围取协议量程——本协议自己写死了行程，不另立常量）。
//
// **2026-09-12 整批删除：五个 make*（通用 / 定位 / 扇扫 / 方位循环 / 停止）+ 两个 send*
// （告警复位 / 标零）。** 七口零外部调用者，唯一使用者是 makeMoveCollector 调 makePosition，
// 遂就地内联。删的理由是**不够灵活、够不着需求**（用户裁定）：它们一律"两轴同档同参"，而
// 协议的七档是**逐轴独立**的——告警复位、标零、停止在协议表里都分方位/俯仰两个位，上行的
// BIT 状态字也分方位告警(10 位)与俯仰告警(11 位)。"两轴一起"是这批口自己加的限制，不是
// 协议的。真需求（单轴复位、一轴定位另一轴扇扫、按 BIT 位分轴处置）一个都表达不了。
// 重建等 UI 轮：那时才知道调用面真正要什么形状，现在补一批新的仍是猜。
// ============================================================
class McztDevice final : public GMBDevice<PcapHandle, McztCollector>
{
    Q_OBJECT

public:
    using GMBDevice::GMBDevice;

    // 云台装配模型（「用哪个约定」的唯一落点，同 SqafDevice::kModel）：轴向/符号由
    // PanTiltModel 固定（pan 绕 -ẑ、tilt 绕 x̂，ENU），作动范围取**协议量程**——MCZT 的协议
    // 自己就写死了行程上下限，不像 Pelco-D 要另立常量。
    static const PanTiltModel kModel;

private:
    // 云台族可变点之一：照目标造一只**两轴同时定位**的斗。**速度取本夹宪法默认值**——族口只
    // 给目标，因为 sqaf 的角度定位压根没有速度字段，带上它就有一族成员填不出（族级验收条件）。
    // 要指定速度、要单轴、要扇扫循环，都得由认识型号的那层下单——而那批具名口已整批删除
    // （见类注），重建等 UI 轮定了调用面的形状再说。
    [[nodiscard]] std::shared_ptr<McztCollector> makeMoveCollector(const Actuation &target) const override
    {
        return std::make_shared<McztCollector>(
            McztPanMeta::position(target[0], McztConfig::panSpeedDefault),
            McztTiltMeta::position(target[1], McztConfig::tiltSpeedDefault));
    }

    // 云台族的**几何可变点**（住族基 GMBDeviceBase）：交出本台的装配模型，世界↔云台的
    // 换算由族基就地做完，真逆运动学则在模型自己的 toAngles 里。
    [[nodiscard]] const GimbalModel &model() const override { return kModel; }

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
