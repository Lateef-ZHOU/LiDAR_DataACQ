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
// **本文件只管"字节长什么样"**，不碰设备栈、不碰 run 语义——收集器 / 规格 / 官邸后续各自
// 落地（对仗 sqafGMB 的 SqafVocab，只是本协议份量更足，遂自成一文件而非并进 RunSide）。
//
// **为什么方位与俯仰分成两个类**：协议里它们是两台独立电机、两个独立命令字节、各自一套
// 速度与角度槽位；且**能力不对等**——方位有"连续转动"（循环）而俯仰没有。分成两个类，
// "给俯仰下循环命令"这件事就在类型层面写不出来，不必靠运行期判断或注释约束。
//
// **为什么是具名静态工厂而不是构造函数重载**（原设想）。两条，第一条是硬的：
//   ① **四个零参命令签名必然相同**：hold / stop / clearAlarm / setZero 都不带数据，写不成四个
//      构造函数。（带数据的三个倒是不撞——rotate 一参、position 两参、scan **三参**，参数个数
//      各不相同。）
//   ② 绕开①的办法是把模式枚举当第一个参数，四个构造函数靠参数个数区分——能编译，但**丢掉
//      了"模式↔参数个数"的配对约束**，代价具体到一行：`PanCommand(PanCmd::Position, 123.45)`
//      忘了给速度，会静默落到"两参"那个重载上，变成"以 123.45°/s 转圈、角度槽为 0"——发出去
//      的是另一条命令。具名工厂那边 `position(123.45)` 是编译错误。
// 具名工厂另合"每个命令只收它真正需要的参数"这一意图，调用点也自证语义
// （`PanCommand::scan(0, 90, 10)` 一眼看得出是扇扫）；形制同族里本就有——SqafVocab 的
// buildLongitude / buildMove 就是命令的具名构造口，只是写成了自由函数。
// 构造函数私有：造一条命令的唯一入口就是这七个（俯仰六个）具名口。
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

// ── 命令位（方位 / 俯仰各一字节，恰一位置 1）─────────────────────────────────
// 协议表按位列举；两侧位号对齐，只是俯仰没有 00 位（连续转动）。
// 04 位在表里留空 —— **即"什么都不做、维持现状"**，是本协议的空操作，故作两个命令类的
// 默认值：只想动一个轴时，另一个轴给 Hold，它就不会被这一帧影响。
enum class PanCmd : quint8
{
    Rotate = 1u << 0,     // 方位连续转动（循环）——**俯仰没有这一档**
    Position = 1u << 1,   // 方位定位
    ClearAlarm = 1u << 2, // 方位告警复位
    SetZero = 1u << 3,    // 方位标零
    Hold = 1u << 4,       // （表内留空）维持现状：本帧不干预本轴
    Scan = 1u << 5,       // 方位扇扫
    Stop = 1u << 6,       // 方位停止
};
enum class TiltCmd : quint8
{
    Position = 1u << 1,   // 俯仰定位
    ClearAlarm = 1u << 2, // 俯仰告警复位
    SetZero = 1u << 3,    // 俯仰标零
    Hold = 1u << 4,       // （表内留空）维持现状：本帧不干预本轴
    Scan = 1u << 5,       // 俯仰扇扫
    Stop = 1u << 6,       // 俯仰停止
};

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

// ============================================================
// PanCommand — 一帧里"方位轴那一半"的意图（命令位 + 它自己那三个槽位的已编码值）。
// 值类，六件特殊成员全编译器生成（成员皆非 const 值 → 两态封门纪律的态②）。
// 槽位复用如协议：定位角与扇扫起始角共用 angle1 槽，扇扫终止角独占 angle2 槽；用不到的
// 槽位恒零（Hold / Stop / 告警复位 / 标零三类都不带数据）。
// ============================================================
class PanCommand
{
public:
    // ── 七个具名口（对应协议表的七个位）──
    // 不带数据的四个：
    [[nodiscard]] static PanCommand hold() { return PanCommand(PanCmd::Hold); }             // 默认：维持现状
    [[nodiscard]] static PanCommand stop() { return PanCommand(PanCmd::Stop); }
    [[nodiscard]] static PanCommand clearAlarm() { return PanCommand(PanCmd::ClearAlarm); }
    [[nodiscard]] static PanCommand setZero() { return PanCommand(PanCmd::SetZero); }
    // 只要速度的一个（连续转动 = 一直转圈，无终点故无角度）：
    [[nodiscard]] static PanCommand rotate(const double speedDps)
    {
        return PanCommand(PanCmd::Rotate, PanSpeed2Code(speedDps));
    }
    // 要目标 + 速度的一个：
    [[nodiscard]] static PanCommand position(const double targetDeg, const double speedDps)
    {
        return PanCommand(PanCmd::Position, PanSpeed2Code(speedDps), PanAngle2Code(targetDeg));
    }
    // 要起止 + 速度的一个（扇扫 = 在一段角度范围内来回）：
    [[nodiscard]] static PanCommand scan(const double startDeg, const double endDeg, const double speedDps)
    {
        return PanCommand(PanCmd::Scan, PanSpeed2Code(speedDps), PanAngle2Code(startDeg), PanAngle2Code(endDeg));
    }

    // ── 供 buildFrame 取材：已编码值，直接进槽位 ──
    [[nodiscard]] quint8 cmd() const noexcept { return static_cast<quint8>(cmd_); }
    [[nodiscard]] quint16 speed() const noexcept { return speed_; }
    [[nodiscard]] quint32 angle1() const noexcept { return angle1_; } // 定位角 / 扇扫起始
    [[nodiscard]] quint32 angle2() const noexcept { return angle2_; } // 扇扫终止

private:
    // 私有：造一条方位命令的唯一入口是上面七个具名口——用不到的槽位在此默认为零，
    // 各具名口只填自己那几个，"扇扫忘了给终止角"之类写不出来。
    explicit PanCommand(const PanCmd cmd, const quint16 speed = 0,
                        const quint32 angle1 = 0, const quint32 angle2 = 0)
        : cmd_(cmd), speed_(speed), angle1_(angle1), angle2_(angle2) {}

    PanCmd cmd_;
    quint16 speed_;
    quint32 angle1_, angle2_;
};

// ============================================================
// TiltCommand — 一帧里"俯仰轴那一半"。与 PanCommand 逐条对仗，**少一个 rotate**：协议表
// 的俯仰 00 位是空的，本轴没有连续转动这档（物理上也讲得通——俯仰只有 -2°~+92° 一段行程）。
// 角度用有符号域（协议：负数采用补码形式）。
// ============================================================
class TiltCommand
{
public:
    [[nodiscard]] static TiltCommand hold() { return TiltCommand(TiltCmd::Hold); } // 默认：维持现状
    [[nodiscard]] static TiltCommand stop() { return TiltCommand(TiltCmd::Stop); }
    [[nodiscard]] static TiltCommand clearAlarm() { return TiltCommand(TiltCmd::ClearAlarm); }
    [[nodiscard]] static TiltCommand setZero() { return TiltCommand(TiltCmd::SetZero); }
    [[nodiscard]] static TiltCommand position(const double targetDeg, const double speedDps)
    {
        return TiltCommand(TiltCmd::Position, TiltSpeed2Code(speedDps), TiltAngle2Code(targetDeg));
    }
    [[nodiscard]] static TiltCommand scan(const double startDeg, const double endDeg, const double speedDps)
    {
        return TiltCommand(TiltCmd::Scan, TiltSpeed2Code(speedDps), TiltAngle2Code(startDeg), TiltAngle2Code(endDeg));
    }

    [[nodiscard]] quint8 cmd() const noexcept { return static_cast<quint8>(cmd_); }
    [[nodiscard]] quint16 speed() const noexcept { return speed_; }
    [[nodiscard]] qint32 angle1() const noexcept { return angle1_; } // 定位角 / 扇扫起始
    [[nodiscard]] qint32 angle2() const noexcept { return angle2_; } // 扇扫终止

private:
    explicit TiltCommand(const TiltCmd cmd, const quint16 speed = 0,
                         const qint32 angle1 = 0, const qint32 angle2 = 0)
        : cmd_(cmd), speed_(speed), angle1_(angle1), angle2_(angle2) {}

    TiltCmd cmd_;
    quint16 speed_;
    qint32 angle1_, angle2_;
};

// ── 累加和：不含帧头帧尾自身，取低 8 位（下行/上行同法，故收 [begin, end) 半开区间）──
[[nodiscard]] inline quint8 checksum(const quint8 *first, const quint8 *last)
{
    quint32 sum = 0;
    for (const quint8 *p = first; p != last; ++p)
        sum += *p;
    return static_cast<quint8>(sum & 0xFF);
}

// ============================================================
// buildFrame — 一个方位命令 + 一个俯仰命令 → 30 字节 UDP 载荷。
// **两轴各给各的，默认都是 Hold（维持现状）**：只想动一个轴就只写那一个实参，另一个轴不受
// 本帧影响。载荷即整帧（帧头/校验/帧尾都是 MCZT 自己的成帧，不是 UDP 的）——以太/IP/UDP
// 那层信封归 PcapHandle::onTX，两层信封各司其层。
// ============================================================
[[nodiscard]] inline QByteArray buildFrame(const PanCommand &pan = PanCommand::hold(),
                                           const TiltCommand &tilt = TiltCommand::hold())
{
    QByteArray frame(DownSize, '\0'); // 预留三字节靠这一次零填到位，下面不再碰
    auto *p = reinterpret_cast<quint8 *>(frame.data());
    p[0] = HeadHi;
    p[1] = HeadLo;
    p[DownPanCmdOff] = pan.cmd();
    p[DownTiltCmdOff] = tilt.cmd();
    qToBigEndian<quint16>(pan.speed(), p + DownPanSpeedOff);
    qToBigEndian<quint32>(pan.angle1(), p + DownPanAngle1Off);
    qToBigEndian<quint32>(pan.angle2(), p + DownPanAngle2Off);
    qToBigEndian<quint16>(tilt.speed(), p + DownTiltSpeedOff);
    qToBigEndian<qint32>(tilt.angle1(), p + DownTiltAngle1Off);  // 有符号大端写出即补码
    qToBigEndian<qint32>(tilt.angle2(), p + DownTiltAngle2Off);
    p[DownChecksumOff] = checksum(p + DownPanCmdOff, p + DownChecksumOff); // [2, 27)：不含帧头、不含自身
    p[DownTailOff] = TailHi;
    p[DownTailOff + 1] = TailLo;
    return frame;
}

// ── 常用成帧（都是 buildFrame 的调用者，不另开通路）────────────────────────────
// 两轴同时定位：最常用的一条（对仗 sqafGMB 的"角度到位"）。
[[nodiscard]] inline QByteArray buildPosition(const double panDeg, const double panSpeedDps,
                                              const double tiltDeg, const double tiltSpeedDps)
{
    return buildFrame(PanCommand::position(panDeg, panSpeedDps),
                      TiltCommand::position(tiltDeg, tiltSpeedDps));
}

// 两轴同时停止（打断 / 拆机都发它）。
[[nodiscard]] inline QByteArray buildStop()
{
    return buildFrame(PanCommand::stop(), TiltCommand::stop());
}

// 两轴同时扇扫（各自的起止与速度互不相干，故六个参数都要给）。
[[nodiscard]] inline QByteArray buildScan(const double panStartDeg, const double panEndDeg,
                                          const double panSpeedDps, const double tiltStartDeg,
                                          const double tiltEndDeg, const double tiltSpeedDps)
{
    return buildFrame(PanCommand::scan(panStartDeg, panEndDeg, panSpeedDps),
                      TiltCommand::scan(tiltStartDeg, tiltEndDeg, tiltSpeedDps));
}

// 方位循环（一直转圈）；俯仰无此档，故另一轴只能 Hold 或由调用方另给。
[[nodiscard]] inline QByteArray buildPanRotate(const double panSpeedDps)
{
    return buildFrame(PanCommand::rotate(panSpeedDps));
}

// 两轴告警复位。
[[nodiscard]] inline QByteArray buildClearAlarm()
{
    return buildFrame(PanCommand::clearAlarm(), TiltCommand::clearAlarm());
}
} // namespace McztVocab
