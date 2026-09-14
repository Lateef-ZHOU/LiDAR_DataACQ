#pragma once
#include <optional>
#include <algorithm> // std::copy（四个量写进四格 optional）
#include <array>
#include <utility>
#include <vector>
#include <QByteArray>
#include "Algorithm/SO3.h"                // PanTiltModel（造斗收的目标位形）
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/GMBDevice.h"             // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/mcztGMB/McztConfig.h"  // 型号夹宪法
#include "Device/mcztGMB/McztRunSide.h" // 运行侧：运动参数 + 成帧 + 收集器 + 规格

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
//   ① 族口落地 makeMoveCollector：照目标位形造一只两轴定位斗，速度取本夹宪法默认值。
//      另有型号专有下单口 makeCollector(水平意图, 俯仰意图)（2026-09-14 UI 轮重建，逐轴独立）。
//   ② 常态灶的解析口 decodeStream：200Hz 自动上报**不因有没有 run 而中断**；一帧同报两轴，
//      解一次同时交出回显角与喂斗的四个量。写模型、刷状态栏、喂斗归族层与机制层（2026-09-13）。
//   ③ **是一台 pan-tilt 云台**：族层写死用 `PanTiltModel` 反解与表达位形（2026-09-13）。演进两步：
//      2026-09-12 由 `static const PanTiltModel kModel` + `model()` 改为继承，2026-09-13 连继承也删了
//      ——继承来的那台模型零读者。设备的真实行程住 McztVocab 两个 *2Code 的钳位里。
//
// **2026-09-12 整批删除：五个 make*（通用 / 定位 / 扇扫 / 方位循环 / 停止）+ 两个 send*
// （告警复位 / 标零）。** 七口零外部调用者，唯一使用者是 makeMoveCollector 调 makePosition，
// 遂就地内联。删的理由是**不够灵活、够不着需求**（用户裁定）：它们一律"两轴同档同参"，而
// 协议的七档是**逐轴独立**的——告警复位、标零、停止在协议表里都分方位/俯仰两个位，上行的
// BIT 状态字也分方位告警(10 位)与俯仰告警(11 位)。"两轴一起"是这批口自己加的限制，不是
// 协议的。真需求（单轴复位、一轴定位另一轴扇扫、按 BIT 位分轴处置）一个都表达不了。
// 重建等 UI 轮：那时才知道调用面真正要什么形状，现在补一批新的仍是猜。
// **2026-09-14 UI 轮已重建**：只立一个 makeCollector(McztPanMeta, McztTiltMeta)，两轴意图各给各的；
// 设备页据此下"前往水平 / 前往垂直 / 水平扇扫 / 水平循环 / 垂直扇扫"。告警复位、标零等仍待需要时再加。
// ============================================================
class McztDevice final : public GMBDevice<PcapHandle, McztCollector>
{
    Q_OBJECT

public:
    using GMBDevice::GMBDevice;

    // **型号专有下单口**（2026-09-14 UI 轮重建）：两轴各给一份意图，**逐轴独立**——协议的七档本就是
    // 逐轴的（前往水平 = 水平定位 + 俯仰保持；水平扇扫 / 循环、垂直扇扫同理）。族口 moveTo 只会
    // "两轴同时定位"，这些它表达不了。扇扫 / 循环恒不判齐，只能取消。
    [[nodiscard]] std::shared_ptr<McztCollector> makeCollector(const McztPanMeta &pan, const McztTiltMeta &tilt) const
    {
        return std::make_shared<McztCollector>(pan, tilt);
    }

private:
    // 云台族可变点之一：照目标造一只**两轴同时定位**的斗。**速度取本夹宪法默认值**——族口只
    // 给目标，因为 sqaf 的角度定位压根没有速度字段，带上它就有一族成员填不出（族级验收条件）。
    // 要指定速度、要单轴、要扇扫循环，都得由认识型号的那层下单——而那批具名口已整批删除
    // （见类注），重建等 UI 轮定了调用面的形状再说。
    [[nodiscard]] std::shared_ptr<McztCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const override
    {
        if (!target)
            return nullptr; // 够不着：空份额往上走，失败路是响的（见族口那侧的注）
        return makeCollector(McztPanMeta::position(target->pan(), McztConfig::panSpeedDefault),
                             McztTiltMeta::position(target->tilt(), McztConfig::tiltSpeedDefault));
    }

    // [worker] 族层常态灶的解析口。本云台 200Hz 自动上报，**不因有没有 run 而中断**，且一帧同报
    // 两轴：解一次（`McztVocab::decodeUplink`），同时交出回显用的 {pan, tilt} 与喂斗的四个量。
    // **喂斗的字节指向本官邸的 `uplink_`**（`fromRawData`，不拷）：机制层在同一次同步派发里就喂给
    // 斗，斗深拷取走；下一帧才覆写。**四格是 `std::optional<double>`**（2026-09-13 与 Sqaf 统一形制）；
    // 本卡一帧四量齐全，写进去的四格恒全有值。
    // **BIT 状态字仍不读**：去向是新 UI 的单设备窗口（用户 2026-09-13），届时从 raw 取。
    [[nodiscard]] std::pair<std::vector<double>, QByteArray> decodeStream(const QByteArray &raw) override
    {
        const auto u = McztVocab::decodeUplink(raw);
        if (!u)
            return {}; // 长度 / 帧头 / 帧尾 / 累加和任一不对：不回显、不喂斗
        std::copy(u->begin(), u->end(), uplink_.begin());
        return {std::vector<double>{(*u)[McztVocab::SlotPan], (*u)[McztVocab::SlotTilt]},
                QByteArray::fromRawData(reinterpret_cast<const char *>(uplink_.data()),
                                        sizeof(std::optional<double>) * uplink_.size())};
    }

    // [仅 worker] 喂斗字节的落脚处：`fromRawData` 视图指向它，故必须是成员（局部量出了本口即亡）。
    std::array<std::optional<double>, 4> uplink_{}; // 下标见 McztVocab::Slot*
};

