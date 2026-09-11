#pragma once
#include <algorithm> // std::clamp（量程钳位——发给电机的最后一道闸）
#include <cmath>     // std::lround（角/速度 → 设备码）
#include <QByteArray>
#include <QtEndian> // qToBigEndian / qFromBigEndian（本协议全字段大端）
#include <QtGlobal>

// ============================================================
// McztVocab.h — MCZT46 电机云台的**协议实现层**（收发词汇典）。
// 依据：《MCZT46通讯协议》v1.0（2025-12-15，李鹏）。以太网 UDP：
//   伺服 192.168.6.6:2000 ← 控制主机 192.168.6.10:1000。
//
// **本文件只管"字节长什么样"**：帧常量 / 命令位 / 量程 / 角速度↔设备码 / 累加和。
// 成帧（8 个槽位怎么填）在邻居 McztRunSide.h——那一步要认识 McztMoveMeta，是 run 侧的事。
//
// **方位与俯仰共用一个命令枚举 AxisCmd**（2026-09-04 由 PanCmd/TiltCmd 两个枚举合并）：
// 协议表里两轴的位号完全对齐，唯一差别是俯仰的 00 位留空（没有"连续转动"）。为这一个差别
// 立两个类型，代价是 McztMoveMeta 的两半无法同形——而那 8 个字段本就该是对称的两组
// {模式, 起始角, 终止角, 速度}，正对着线上那 8 个槽位。
// **代价如实记**：合并后"给俯仰下 Rotate"从**编译不过**降级为**运行期降格**（tiltCmdOf 把它
// 折成 Hold）。降格必须显式做——照发 0x01 是往协议未定义的位上写字节，那比"不干预"危险。
// ============================================================
namespace McztVocab
{
// ── 帧常量 ──────────────────────────────────────────────────────────────────
// 每个字段"先发高字节，再发低字节"——全协议大端，含帧头帧尾自身。
inline constexpr quint8 HeadHi = 0xEB, HeadLo = 0x90;
inline constexpr quint8 TailHi = 0x14, TailLo = 0x6F;

// 下行（主机 → 伺服）30 字节：
//   [0..1] 帧头 | [2] 方位命令 | [3] 俯仰命令 | [4..5] 方位速度 | [6..9] 方位定位角/扇扫起始
//   [10..13] 方位扇扫终止 | [14..15] 俯仰速度 | [16..19] 俯仰定位角/扇扫起始
//   [20..23] 俯仰扇扫终止 | [24..26] 预留 | [27] 累加和 | [28..29] 帧尾
inline constexpr int DownSize = 30;
inline constexpr int DownPanCmdOff = 2;
inline constexpr int DownTiltCmdOff = 3;
inline constexpr int DownPanSpeedOff = 4;
inline constexpr int DownPanAngle1Off = 6;
inline constexpr int DownPanAngle2Off = 10;
inline constexpr int DownTiltSpeedOff = 14;
inline constexpr int DownTiltAngle1Off = 16;
inline constexpr int DownTiltAngle2Off = 20;
inline constexpr int DownReservedOff = 24; // 3 字节预留，恒零
inline constexpr int DownChecksumOff = 27;
inline constexpr int DownTailOff = 28;

// 上行（伺服 → 主机）20 字节，**200Hz 自动上报**：
//   [0..1] 帧头 | [2..3] BIT 状态 | [4..5] 方位速度 | [6..9] 方位角度
//   [10..11] 俯仰速度 | [12..15] 俯仰角度 | [16] 预留 | [17] 累加和 | [18..19] 帧尾
// （解析归后续的收集器，此处只把布局钉下来——协议数字唯一住协议层。）
inline constexpr int UpSize = 20;
inline constexpr int UpStatusOff = 2;
inline constexpr int UpPanSpeedOff = 4;
inline constexpr int UpPanAngleOff = 6;
inline constexpr int UpTiltSpeedOff = 10;
inline constexpr int UpTiltAngleOff = 12;
inline constexpr int UpChecksumOff = 17;
inline constexpr int UpTailOff = 18;

// 上行 BIT 状态位（大端 quint16，位号即协议表的"NN 位"；表里留空的位不列）。
enum Status : quint16
{
    PanFault = 1u << 1,       // 方位故障
    TiltFault = 1u << 2,      // 俯仰故障
    TiltLimit0 = 1u << 5,     // 俯仰 0° 限位
    TiltLimit90 = 1u << 6,    // 俯仰 90° 限位
    PanDriverFault = 1u << 7, // 方位驱动器故障
    TiltDriverFault = 1u << 8,// 俯仰驱动故障
    PanAlarm = 1u << 10,      // 方位告警
    TiltAlarm = 1u << 11,     // 俯仰告警
};

// ── 命令位（方位 / 俯仰各一字节：**要么恰一位置 1，要么全零**）───────────────────
// 协议表按位列举，两轴位号对齐，故合成一个枚举（差异只在俯仰无 00 位，见 tiltCmdOf）。
//
// **"维持现状"是整字节全零，不是某一位**（2026-09-11 更正，用户核过真表）：位 4 在表里是
// 空格，我们从前把"空格"读成了"这一位就是空操作"，于是拿 `1u << 4` 当 Hold 发上线。真相是
// **位 4 是保留位、不许写**；协议的空操作是命令字节**一位都不置**——本轴自然不受本帧干预。
// **这个误读很容易再犯**：协议表里的空格既可能是"保留"也可能是"未使用"，而两者对写入方的
// 要求恰好相反——前者禁写，后者随意。拿不准时按禁写办，代价只是少一个可用位。
// 于是 Hold 恒为 0，且**保留位全栈无一处被写**（成帧只写 static_cast<quint8>(cmd)）。
enum class AxisCmd : quint8
{
    Hold = 0,             // 维持现状 = 整字节全零：本帧不干预本轴（本协议的空操作）
    Rotate = 1u << 0,     // 连续转动（循环）——**协议表里只有方位有**，俯仰见 tiltCmdOf
    Position = 1u << 1,   // 定位
    ClearAlarm = 1u << 2, // 告警复位
    SetZero = 1u << 3,    // 标零
    // 位 4 —— **保留，不许写**（从前误当 Hold 用，见上）
    Scan = 1u << 5,       // 扇扫
    Stop = 1u << 6,       // 停止
};

// 俯仰命令字节的最后一道过滤：协议表的俯仰 00 位**留空**（本轴无连续转动档，物理上也讲得通
// ——俯仰只有 -2°~+92° 一段行程）。给了 Rotate 就折成 Hold（本帧不干预俯仰），**不照发 0x01**
// ——那是往一个协议没定义的位上写字节，比"什么都不做"危险得多。
[[nodiscard]] inline AxisCmd tiltCmdOf(const AxisCmd cmd) noexcept
{
    return cmd == AxisCmd::Rotate ? AxisCmd::Hold : cmd;
}

// ── 各命令用得到哪几个槽位（协议表；四个不带数据的命令三槽全不用）────────────────
// 成帧时据此把用不上的槽位写零：**同一个模式恒出同一串字节**，meta 里那些与本模式无关的
// 残留值不会漏到线上。
[[nodiscard]] inline bool usesSpeed(const AxisCmd c) noexcept
{
    return c == AxisCmd::Rotate || c == AxisCmd::Position || c == AxisCmd::Scan;
}
[[nodiscard]] inline bool usesStart(const AxisCmd c) noexcept
{
    return c == AxisCmd::Position || c == AxisCmd::Scan; // 定位角与扇扫起始角共用 angle1 槽
}
[[nodiscard]] inline bool usesEnd(const AxisCmd c) noexcept { return c == AxisCmd::Scan; }

// 本命令是否**没有自然终点**：扇扫在两个角度之间来回、循环一直转圈，两者都不会自己停下
// （协议也报不出"异常退出"）。规格据此关掉看门狗、收集器据此恒不判到位——这类 run 只能被
// 取消（用户裁定 2026-09-04：不做过度设计）。
[[nodiscard]] inline bool isContinuous(const AxisCmd c) noexcept
{
    return c == AxisCmd::Rotate || c == AxisCmd::Scan;
}

// ── 物理量程（协议表写死；两轴各不相同，不共用常量）──────────────────────────
inline constexpr double PanSpeedMax = 40.0;  // °/s（码 0~400，分辨率 0.1°/s）
inline constexpr double PanAngleMin = 0.0;   // °（码 0~36000，分辨率 0.01°）
inline constexpr double PanAngleMax = 360.0;
inline constexpr double TiltSpeedMax = 2.0;  // °/s（码 0~20，分辨率 0.1°/s）
inline constexpr double TiltAngleMin = -2.0; // °（码 -200~9200，分辨率 0.01°，负数补码）
inline constexpr double TiltAngleMax = 92.0;

// ── 角/速度 ↔ 设备码（TX 说 / RX 听在此对望，形制承自 SqafVocab）────────────────
// **一律先钳位再取整**：这是发给电机的最后一道闸。UI 侧的 validator 是第一道，但直发口
// （官邸 send*）与协程都可能绕开 UI，越界角度打到伺服上不是"无反应"那么客气。
[[nodiscard]] inline quint16 PanSpeed2Code(const double dps)
{
    return static_cast<quint16>(std::lround(std::clamp(dps, 0.0, PanSpeedMax) * 10.0));
}
[[nodiscard]] inline quint32 PanAngle2Code(const double deg)
{
    return static_cast<quint32>(std::lround(std::clamp(deg, PanAngleMin, PanAngleMax) * 100.0));
}
[[nodiscard]] inline quint16 TiltSpeed2Code(const double dps)
{
    return static_cast<quint16>(std::lround(std::clamp(dps, 0.0, TiltSpeedMax) * 10.0));
}
// 俯仰角可负：留在有符号域，大端写出即补码（协议原话"负数采用补码形式"）。
[[nodiscard]] inline qint32 TiltAngle2Code(const double deg)
{
    return static_cast<qint32>(std::lround(std::clamp(deg, TiltAngleMin, TiltAngleMax) * 100.0));
}
[[nodiscard]] inline double Code2PanSpeed(const quint16 code) { return code / 10.0; }
[[nodiscard]] inline double Code2PanAngle(const quint32 code) { return code / 100.0; }
[[nodiscard]] inline double Code2TiltSpeed(const quint16 code) { return code / 10.0; }
[[nodiscard]] inline double Code2TiltAngle(const qint32 code) { return code / 100.0; }

// ── 累加和：不含帧头帧尾自身、也不含自己，取低 8 位（上下行同法，故收 [first, last) 半开
//    区间——下行是 [2,27)，上行是 [2,17)）。
[[nodiscard]] inline quint8 checksum(const quint8 *first, const quint8 *last)
{
    quint32 sum = 0;
    for (const quint8 *p = first; p != last; ++p)
        sum += *p;
    return static_cast<quint8>(sum & 0xFF);
}
} // namespace McztVocab
