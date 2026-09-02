#pragma once
#include <cmath> // lround（角→码 / 速度分量 → 整数速度字节）
#include <utility>
#include <QByteArray>
#include <QList>
#include <QtEndian> // qFromBigEndian（RX 应答帧码字段解析）
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel / Actuation（装配模型 + 作动量词汇）
#include "Device/Serial/SerialDevice.h" // 族级词汇 SerialHandle / SerialMoveMeta / PelcoFrame
#include "Device/Serial/sqafGMB/SqafConfig.h" // 型号夹宪法（任务期常量 / kModel 作动范围直读）
#include "Widgets/AppStatusBar.h" // 收集器直刷实时角度（setGMBReceiveStatus 是 const 信号，跨线程安全）

// ============================================================
// sqaf 云台型号夹：词汇典 + 三件套（收集器 / 规格 / 官邸）。信封（FF/地址/校验和）归
// SerialHandle，中间 4 字节的高层协议整本归本夹。
// 分工按 RunBase.h 的「参数 / 收集分家」：
//   · SqafVocab     = 收发词汇典：角↔码 + 4B payload 成词（TX 说与 RX 听在此对望）；
//   · SqafCollector = **一次尝试**的数据侧：语义解析 + 判到位一站（滑窗住斗里）；
//   · SqafSpec      = **一次 run** 的参数侧：按 mode 现场成词 + 停机命令 + 时限 + 造斗；
//   · SqafDevice    = 子夹最高长官：出规格（makeSpec）、词汇直发口 send*、装配模型 kModel。
// 换异构云台 = 平行新增型号夹（编排层不动）；换同构云台 = 只改词汇典里的 pan*/tilt*。
// ============================================================

// ── SqafVocab：本卡收发词汇典 ────────────────────────────────────────────────────
// 提成命名空间而非塞进某一个类：规格要用它成 run 命令（buildLongitude/buildMove/buildStop）、
// 官邸要用它成直发命令（预置位 / 自检 / 查询）、收集器要用它解应答码——三家共用。塞进任一家
// 都会逼另外两家绕道，也会拆散角↔码这一对（TX 说 lon→code、RX 听 code→lon，本就该对望）。
namespace SqafVocab
{
// 应答帧型词汇（帧内第 3 字节；与下方 TX 词汇同典团圆——那边说，这边听）。
enum class RxFrame : quint8
{
    Longitude = 0x59,
    Latitude = 0x5b,
};

enum Direction : quint8
{
    Up = 0x08,
    RightUp = 0x0a,
    Right = 0x02,
    RightDown = 0x12,
    Down = 0x10,
    LeftDown = 0x14,
    Left = 0x04,
    LeftUp = 0x0c,
    Stop = 0x00 // 九宫格中心键，复用 buildStop
};

// ── 角↔码（TX 说 / RX 听在此对望）──────────────
[[nodiscard]] inline quint16 Longitude2Code(const double longitude)
{
    return static_cast<quint16>(std::lround(longitude * 100.0)) % 36000;
}
[[nodiscard]] inline quint16 Latitude2Code(const double latitude)
{
    return 36000 - static_cast<quint16>(std::lround(latitude * 100.0)) % 36000;
}
[[nodiscard]] inline double Code2Longitude(const quint16 code) { return code % 36000 / 100.0; }
[[nodiscard]] inline double Code2Latitude(const quint16 code)
{
    int latitude = 36000 - static_cast<int>(code);
    if (latitude < -18000)
        latitude += 36000;
    else if (latitude >= 18000)
        latitude -= 36000;
    return latitude / 100.0;
}

// 4B 命令 payload 成词内核（长度契约取协议词汇 PelcoFrame::CommandSize——只借长度，不借含义）。
// 词不是帧：信封归 Handle TX 裁决。
[[nodiscard]] inline QByteArray makeCommand(const quint8 cmd1, const quint8 cmd2,
                                            const quint8 d1 = 0, const quint8 d2 = 0)
{
    const char b[PelcoFrame::CommandSize] = {static_cast<char>(cmd1), static_cast<char>(cmd2),
                                             static_cast<char>(d1), static_cast<char>(d2)};
    return {b, PelcoFrame::CommandSize};
}

[[nodiscard]] inline QByteArray buildStop() { return makeCommand(0x00, 0x00); }

// 云台到位：pan(经度) / tilt(纬度) 绝对角 → 设备码 → 命令 payload
[[nodiscard]] inline QByteArray buildLongitude(const double lon)
{
    const quint16 c = Longitude2Code(lon);
    return makeCommand(0x00, 0x4b, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
}
[[nodiscard]] inline QByteArray buildLatitude(const double lat)
{
    const quint16 c = Latitude2Code(lat);
    return makeCommand(0x00, 0x4d, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
}

// 方向连续运动：带符号速度分量 (vh,vv) → 方向位（Right/Left/Up/Down）+ 速度大小；全零即停止。
[[nodiscard]] inline QByteArray buildMove(const int vh, const int vv)
{
    if (vh == 0 && vv == 0)
        return buildStop();
    quint8 dir = 0;
    if (vh > 0) dir |= Right; else if (vh < 0) dir |= Left;
    if (vv > 0) dir |= Up;    else if (vv < 0) dir |= Down;
    const auto mag = [](const int x) { return static_cast<quint8>(x < 0 ? -x : x); };
    return makeCommand(0x00, dir, mag(vh), mag(vv));
}

// 预置位 set/clear（也复用于自检 0xd3 / 角度实时回传 0xc8 等设置型扩展命令：code 传对应功能字）
[[nodiscard]] inline QByteArray buildPresetting(const quint8 code, const bool setFlag)
{
    return makeCommand(0x00, setFlag ? 0x03 : 0x07, 0x00, code);
}
} // namespace SqafVocab

// ── SqafCollector：一次尝试的收集器（语义解析 + 判到位一站）────────────────────────
// Handle 成帧后上抛恰一完整已过关帧（PelcoFrame::Size 步长切帧循环对单帧退化兼容，防御性
// 保留）：折进滑窗 [cur_h, cur_v, prev_h, prev_v]，本批出现过经纬度应答才判到位，顺手刷状态
// 栏实时角度。判到位 = 速度归零（cur == prev——设备同源同精度，严格 ==）+ Angle 模式再判贴近
// 目标（target/angleTol 从 meta/宪法取）。
//
// **滑窗随斗走（一次尝试一只新的，零初始化）**，不再是官邸的跨 run 长寿成员。旧注曾主张
// 「跨 run 持续跟踪不清零」更正确，实则相反：长寿滑窗在新 run 首帧到达时 prev 仍是**上一轮
// 停稳的值**，若云台尚未起转，cur == prev 当场成立 → **误判到位**（旧码仅在 Angle 模式靠
// 目标判据兜住，Direc 模式裸奔）。零初始化后 prev = 0，首帧后除非真值恰为 0 才可能撞上，
// 严格更安全。[首建观察点：真值恰 0.00 的边界；根治是「首帧不判」，本次不改行为]
class SqafCollector final : public Collector
{
public:
    SqafCollector(SerialMoveMeta meta, const AppStatusBar &statusBar)
        : meta_(std::move(meta)), statusBar_(statusBar) {}

    // [worker] 进料 + 判齐一口：true = 到位。
    bool feed(const QByteArray &frames) override
    {
        bool got = false;
        for (qsizetype i = 0; i + PelcoFrame::Size <= frames.size(); i += PelcoFrame::Size)
            got |= fold(frames.constData() + i);
        if (!got)
            return false; // 无经纬度应答：继续等
        statusBar_.setGMBReceiveStatus({angle_[0], angle_[1]}); // const 信号，跨线程队列派发
        if (angle_[0] != angle_[2] || angle_[1] != angle_[3])
            return false; // 速度未归零：仍在转
        if (meta_.mode == SerialMoveMeta::Mode::Angle &&
            (std::abs(angle_[0] - meta_.value[0]) >= SqafConfig::angleTol ||
             std::abs(angle_[1] - meta_.value[1]) >= SqafConfig::angleTol))
            return false; // 停着但不在目标上（未启动/半途）：继续等
        return true;      // 到位
    }

    // ── 型号自定读口：成品是**结构化状态**，不是字节 ──
    // 旧架构曾把 double[4] 经 reinterpret_cast 硬塞成 QByteArray 字节成品交差（takeFrame
    // 时代的形制之债），今直接出作动量。实测角回喂标定时由使用端 dynamic_pointer_cast 取用。
    [[nodiscard]] Actuation measured() const { return {angle_[0], angle_[1]}; }

private:
    // 单帧折入滑窗：经度 / 纬度各维护 cur/prev；返回是否为经纬度应答帧（未知帧型不折）。
    bool fold(const char *frame)
    {
        const auto *p = reinterpret_cast<const unsigned char *>(frame);
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<SqafVocab::RxFrame>(p[3]))
        {
        case SqafVocab::RxFrame::Longitude:
            angle_[2] = angle_[0];
            angle_[0] = SqafVocab::Code2Longitude(code);
            return true;
        case SqafVocab::RxFrame::Latitude:
            angle_[3] = angle_[1];
            angle_[1] = SqafVocab::Code2Latitude(code);
            return true;
        default:
            return false;
        }
    }

    const SerialMoveMeta meta_;     // 本次运动的意图（判到位以它为参照）
    const AppStatusBar &statusBar_; // 实时角度回显口
    double angle_[4] = {};          // [仅 worker] RX 滑窗 [cur_h, cur_v, prev_h, prev_v]
};

// ── SqafSpec：一次 run 的运动参数（[主] const、随 run 长持）──────────────────────
class SqafSpec final : public RunSpec<SqafCollector>
{
public:
    SqafSpec(SerialMoveMeta meta, const AppStatusBar &statusBar)
        : meta_(std::move(meta)), statusBar_(statusBar) {}

    // 命令按 mode 现场成词（定位双包 / 移动单包）。Direc 的 Actuation→整数速度是此处的速率
    // 解释（符号即方向、绝对值即速度，全零 = 停止）。看门狗换斗重发即原样再发本表。
    [[nodiscard]] QList<QByteArray> buildStart() const override
    {
        if (meta_.mode == SerialMoveMeta::Mode::Angle)
            return {SqafVocab::buildLongitude(meta_.value[0]),
                    SqafVocab::buildLatitude(meta_.value[1])};
        return {SqafVocab::buildMove(static_cast<int>(std::lround(meta_.value[0])),
                                     static_cast<int>(std::lround(meta_.value[1])))};
    }

    // 停机命令：让云台真正停转（打断 / 交付后拆机都发它）。
    [[nodiscard]] QList<QByteArray> buildStop() const override { return {SqafVocab::buildStop()}; }

    // 单次尝试时限：本云台统一取宪法常量——到点未到位即换新斗重发（重试是 Device 内政）。
    [[nodiscard]] int timeoutMs() const override { return SqafConfig::expectedDurationMs; }

    [[nodiscard]] SqafCollector makeCollector() const override { return {meta_, statusBar_}; }

private:
    const SerialMoveMeta meta_;
    const AppStatusBar &statusBar_;
};

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（职责对齐 HfnlDevice 之于 hfnlDAQ）。补三件：
//   ① **规格出口 makeSpec**：创建权归官邸（官邸模式），UI 只说意图（meta），型号侧引线
//      （此处是状态栏回显口）由本口就地绑上；
//   ② 词汇直发口 send*（预置位 / 自检 / 角度回传开关 / 查询）——0xd3/0xc8 等魔法码是本卡
//      词汇，不外泄 UI；
//   ③ 装配模型 kModel（作动范围取宪法）。
// 注：族根别名 SerialDevice 已退役（同 PcapDevice，理由见 HfnlDevice.h）。
// ============================================================
class SqafDevice final : public Device<SerialHandle, SqafSpec>
{
    Q_OBJECT

public:
    using Device::Device;

    // 云台装配模型（「用哪个约定」的唯一落点）：三个欧拉角不足以定朝向，还需「轴序/内外旋/
    // 符号」——本质是一个轴矩阵（GimbalModel）。轴向/符号由 PanTiltModel 类型固定（pan 绕
    // -ẑ、tilt 绕 x̂，ENU），作动范围取常量店。
    static const PanTiltModel kModel;

    // 规格出口：调用面拼写 `co_await RunAwaiter(ptz, ptz.makeSpec(SerialMoveMeta{...}))`。
    [[nodiscard]] SqafSpec makeSpec(SerialMoveMeta meta) const
    {
        return {std::move(meta), statusBar_};
    }

    // ── 词汇直发口（UI 只说意图，返 bool；未连接时发送链 [connSend 原语] 已弹状态栏消息）──
    // 走模板层 send 不直连 handle：本层 TX 政策管本层发出的一切——哪天本官邸覆写 onTX
    // （限流/序号/补字段），这些自发报文本就该一并受管。
    // 预置位 set/recall（code = 预置位号，UI 旋钮给）。
    bool sendPresetting(const quint8 code, const bool setFlag) const
    {
        return send({SqafVocab::buildPresetting(code, setFlag)});
    }
    // 自检开关（0xd3 是这台云台的功能码——魔法码归官邸，UI 不背字节）。
    bool sendSelfCheck(const bool on) const { return sendPresetting(0xd3, on); }
    // 角度实时回传开关（0xc8；开 = 持续上报，关 = 停止）。
    bool sendAngleRealtime(const bool on) const { return sendPresetting(0xc8, on); }
    // 单次角度查询（设备回 0x59/0x5b 应答帧，收集器折滑窗——收发词汇在本夹团圆）。
    bool sendQueryLongitude() const { return send({SqafVocab::makeCommand(0x00, 0x51)}); }
    bool sendQueryLatitude() const { return send({SqafVocab::makeCommand(0x00, 0x53)}); }
};

inline const PanTiltModel SqafDevice::kModel{SqafConfig::panMin, SqafConfig::panMax,
                                             SqafConfig::tiltMin, SqafConfig::tiltMax};
