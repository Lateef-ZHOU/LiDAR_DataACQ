#pragma once
#include <cmath>    // lround（角→码）+ abs（判贴近目标）
#include <optional> // 滑窗两格各自可空——"还没收到过"不得冒充"收到过 0"
#include <utility>
#include <QByteArray>
#include <QList>
#include <QtEndian> // qFromBigEndian（RX 应答帧码字段解析）
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel（SqafMoveMeta::target——目标位形）
#include "Device/DeviceBase/SerialProtocol.h"      // PelcoFrame（帧定长 / 命令词长契约）
#include "Device/sqafGMB/SqafConfig.h"  // 型号夹宪法（角度容差 / 任务期时限直读）
#include "Device/GMBCollector.h" // Collector 契约基类 + CollectorLike 钉扣

// ============================================================
// SqafRunSide.h — sqaf 云台型号夹的**运行侧**：收发词汇典 + 运动参数 + 收集器
// （2026-09-05 起规格并入收集器，见 RunBase.h 的 Collector 类注）。
// 官邸单独住 SqafDevice.h——分家理由同 hfnlDAQ / lidarqDAQ：官邸那侧要拖设备栈与状态栏的
// 重依赖（PcapHandle/SerialHandle、AppStatusBar），运行侧这一簇不必背它，本文件对下只依赖
// 帧契约（SerialProtocol）、宪法、RunBase 与 SO3。
// 文件名不叫 Config：SqafConfig.h 才是纯常量店（角度容差 / 作动范围 / 时限），本文件装的是
// 会动的东西——词汇典、参数类、收集器、规格。
//
// 分工按 RunBase.h 的「参数 / 收集分家」：
//   · SqafVocab     = 收发词汇典：角↔码 + 4B payload 成词（TX 说与 RX 听在此对望）；
//   · SqafMoveMeta  = 一次运动的意图（UI 只说意图，命令由规格现场成词）；
//   · SqafCollector = **一次 run 的全部**：按 mode 现场成词 + 停机命令 + 时限 + 造下一只
//                     （指示区）+ 语义解析 + 判到位（收集区，滑窗住斗里）。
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

// 方向连续运动：方向位 + 两轴速度（Pelco-D 速度字节上限 0x3F，见 SqafConfig::speedMax）。
// **直收枚举，不再由带符号速度反推方向**（2026-09-04 复原）：从前形参是 (vh, vv) 两个带符号
// 整数，图的是"九种方向用两个数统一表达"；实际两头都是枚举形态——UI 是八个离散方向键、协议
// 是四个方向位，中间那段"符号编码 → lround → 解回方向位"纯属过路，没换来简洁只换来转换。
// 用不到的那一轴速度由调用方给 0（各方向键就地写明，见 GMBDock）。
[[nodiscard]] inline QByteArray buildMove(const Direction dir, const quint8 hSpeed, const quint8 vSpeed)
{
    if (dir == Stop)
        return buildStop(); // 九宫格中心键：速度多少都不动，退回标准停机词
    return makeCommand(0x00, dir, hSpeed, vSpeed);
}

// 预置位 set/clear（也复用于自检 0xd3 / 角度实时回传 0xc8 等设置型扩展命令：code 传对应功能字）
[[nodiscard]] inline QByteArray buildPresetting(const quint8 code, const bool setFlag)
{
    return makeCommand(0x00, setFlag ? 0x03 : 0x07, 0x00, code);
}
} // namespace SqafVocab

// ============================================================
// SqafMoveMeta — 一次云台运动的运行参数（唯一事实源）：协程只表达意图（哪种运动、什么
// 量值），命令由 SqafCollector::buildStart 就地衍生、判到位也由它以此为参照。
// 两种互不相交形态用 mode 标注——种类分派收在规格 / 收集器实现里。
// 原名 SqafMoveMeta、住当年的连接层文件（今 SerialHandle.h）自称族级；族根别名退役后"传什么参数"归型号自己
// 定，而本族只有 sqaf 一台设备在用它，遂归位型号夹。（数采族那笔同源却走到了另一头：
// PcapAcqMeta 下放 hfnlDAQ 后，第二张卡 LidarQ 也要用，遂升作族级（后于 2026-09-05 整个处决）
// ——判据始终是"数数族里第二个成员用不用它"，本族数出来是 1，故停在型号夹。）
// 不单开文件：本夹只有官邸文件用它，就地即可。
// ============================================================
struct SqafMoveMeta
{
    enum class Mode
    {
        Angle, // 按角度定位：用 target
        Direc, // 按方向连续运动：用 dir + hSpeed/vSpeed
    };

    Mode mode = Mode::Angle; // 标签在前：Angle 那一支可只写 `{.target = g}`

    // ── Mode::Angle ──
    // 目标位形。**类型即参考系**（2026-09-12）：从前是一只裸 `vector<double>`，世界角与云台角
    // 同型、传反也编得过；现在它就是一台摆好的 PanTiltModel，两个分量各有具名读口。
    PanTiltModel target{};

    // ── Mode::Direc ──
    // **方向是枚举、速度是两个无符号数**——协议本就是这三样（见 SqafVocab::buildMove），
    // UI 那头也本就是八个离散方向键。从前这里存的是"带符号速度向量"，两头的枚举形态
    // 被压进 double 的符号再解回来，白过两道转换；2026-09-04 复原。
    SqafVocab::Direction dir = SqafVocab::Stop;
    quint8 hSpeed = 0; // 水平轴速度（该方向用不到此轴时给 0）
    quint8 vSpeed = 0; // 俯仰轴速度（同上）
};

// ── SqafCollector：一次尝试的收集器（语义解析 + 判到位一站）────────────────────────
// **进料恰一帧**：SerialHandle::onRX 摘首帧后 Decode 上抛，契约写死"恒为恰一完整已过关帧，
// 不裹尾"，故本口按单帧解析——与同官邸的 SqafDevice::onStream 读法一致（同一份上抛，两灶
// 本就该同形）。
// [2026-09-04 删] 此处曾有一个"按 PelcoFrame::Size 步长切帧"的循环，名为对多帧退化兼容。它
// 恒只跑一次（死码），且**防错了方向**：真来一批多帧时逐帧折窗会让 cur/prev 变成同一批内相邻
// 两帧的比较，两个几乎同时刻的采样几乎必然相等 → 当场误判到位。那道"防御"制造的正是它要防的
// 故障。
// 折进滑窗 [cur_h, cur_v, prev_h, prev_v]：先滑窗、再写新值。判到位 = 速度归零
// （cur == prev——设备同源同精度，严格 ==）+ Angle 模式再判贴近目标（target/angleTol 从
// meta/宪法取）。
//
// **滑窗随斗走（一次尝试一只新的，零初始化）**，不再是官邸的跨 run 长寿成员。旧注曾主张
// 「跨 run 持续跟踪不清零」更正确，实则相反：长寿滑窗在新 run 首帧到达时 prev 仍是**上一轮
// 停稳的值**，若云台尚未起转，cur == prev 当场成立 → **误判到位**（旧码仅在 Angle 模式靠
// 目标判据兜住，Direc 模式裸奔）。零初始化后 prev = 0，首帧后除非真值恰为 0 才可能撞上，
// 严格更安全。[首建观察点：真值恰 0.00 的边界；根治是「首帧不判」，本次不改行为]
class SqafCollector final : public GMBCollector
{
public:
    explicit SqafCollector(SqafMoveMeta meta) : meta_(std::move(meta)) {}

    // [worker] 进料 + 判齐一口：true = 到位。**收恰一帧**——SerialHandle::onRX 摘首帧后
    // Decode 上抛，契约是"恒为恰一完整已过关帧，不裹尾"，故本口按单帧解析，与同官邸的
    // SqafDevice::onStream 同形（同一份上抛，两灶的读法本就该一致）。
    // 取材顺序：解析 → **先滑窗再写新值** → 判速度归零 → Angle 模式再判贴近目标。
    // 可变点：吃一口应答。**到位没有由 settled() 答，本口不答**（皮会再问一次）。
private: // NVI 可变点：派生只实现、不调用（公开的是基类那张非虚的皮 feed）
    void onFeed(const QByteArray &frame) override
    {
        if (frame.size() < PelcoFrame::Size)
            return; // 短于一帧：不认（正常路径上抛恒是整帧，此判为防御）
        const auto *p = reinterpret_cast<const quint8 *>(frame.constData());
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<SqafVocab::RxFrame>(p[3]))
        {
        case SqafVocab::RxFrame::Longitude:
            hPrev_ = h_;                              // 先滑窗（首帧时它接到的是"空"）
            h_ = SqafVocab::Code2Longitude(code);     // 再写新值
            break;
        case SqafVocab::RxFrame::Latitude:
            vPrev_ = v_;
            v_ = SqafVocab::Code2Latitude(code);
            break;
        default:
            return; // 非经纬度应答：不折窗、不判到位
        }
    }

public: // 恢复：本口之后仍是收集器的公开面

    // 判到位的**全部条件**，写成一处——`feed` 末尾直接返它，`settled()` 也就是它。
    // 于是"收齐了没"全程只有**一个谓词**：feed 的返回值与本口读的是同一份状态。
    // **"上一次"必须真的存在**（2026-09-10 修真 bug）：从前滑窗是 `double angle_[4] = {}`，
    // 于是"没收到过"与"收到过 0.0"长得一模一样——第一条经度应答若恰好解出 0.0，
    // `angle_[0] == angle_[2]` 当场成立，而纬度那半从未收到、`angle_[1] == angle_[3]` 也成立，
    // 判到位遂在**第一帧**就返真。方向键连动（Direc 跳过角度容差那一支）首当其冲，角度定位到
    // (0°, 0°) 同理。改 optional 之后，"没有上一次"结构性地不等于"上一次是 0"。
    [[nodiscard]] bool settled() const override
    {
        if (!h_ || !hPrev_ || *h_ != *hPrev_)
            return false; // 方位：没收够两次 / 两次不等 ⇒ 仍在转
        if (!v_ || !vPrev_ || *v_ != *vPrev_)
            return false; // 俯仰：同上
        if (meta_.mode == SqafMoveMeta::Mode::Angle &&
            (std::abs(*h_ - meta_.target.pan()) >= SqafConfig::angleTol ||
             std::abs(*v_ - meta_.target.tilt()) >= SqafConfig::angleTol))
            return false; // 停着但不在目标上（未启动/半途）：继续等
        return true;      // 到位
    }


    // ── 型号自定读口：成品是**结构化状态**，不是字节 ──
    // 旧架构曾把 double[4] 经 reinterpret_cast 硬塞成 QByteArray 字节成品交差（takeFrame
    // 时代的形制之债），今直接出作动量。实测角回喂标定时由使用端 dynamic_pointer_cast 取用。
    // **只在 settled() 之后有意义**：没收到过就交 0，那是占位不是读数（判到位从不看本口，
    // 它读的是上面那两格 optional）。
    [[nodiscard]] std::vector<double> measured() const override
    {
        return {h_.value_or(0.0), v_.value_or(0.0)};
    }

    // 本次被命令去的位形。**只有角度定位档有**：方向键连动给的是方向枚举加两轴速度，
    // 没有目标可言，返空。
    [[nodiscard]] std::vector<double> commanded() const override
    {
        if (meta_.mode != SqafMoveMeta::Mode::Angle)
            return {};
        return {meta_.target.pan(), meta_.target.tilt()};
    }

    // ── 指示区：命令 / 时限 / 造下一只（[主]，纯函数纪律）──
    // 命令按 mode 现场成词（定位双包 / 移动单包）。看门狗换斗重发即原样再发本表。
    // 两支都是**直取 meta 字段下发**：Direc 那支从前要 lround + 符号反推方向，现在 meta 里
    // 存的就是方向枚举与两轴速度，此处零转换。
    [[nodiscard]] QList<QByteArray> buildStart() const override
    {
        if (meta_.mode == SqafMoveMeta::Mode::Angle)
            return {SqafVocab::buildLongitude(meta_.target.pan()),
                    SqafVocab::buildLatitude(meta_.target.tilt())};
        return {SqafVocab::buildMove(meta_.dir, meta_.hSpeed, meta_.vSpeed)};
    }
    // 停机命令：让云台真正停转（打断路发它；覆写基类的空表默认）。
    [[nodiscard]] QList<QByteArray> buildStop() const override { return {SqafVocab::buildStop()}; }
    // 单次尝试时限：本云台统一取宪法常量——到点未到位即换新斗重发（重试是 Device 内政）。
    [[nodiscard]] int timeoutMs() const override { return SqafConfig::expectedDurationMs; }
    // 造下一只：同意图、空滑窗。**只读 const 的 meta_**，故与 worker 的 feed 并发安全。
    [[nodiscard]] std::shared_ptr<GMBCollector> makeSelf() const override
    {
        return std::make_shared<SqafCollector>(meta_);
    }

private:
    // ── 指示区（const：出生即定，多线程只读）──
    const SqafMoveMeta meta_; // 本次运动的意图（成命令 / 判到位都以它为参照）
    // ── 收集区（[仅 worker] 可写）──
    // 判到位专用滑窗：每轴两格（当前 / 上一次），**四格各自可空**——判"速度归零"要拿当前值跟
    // 上一次比，而"还没收到过"必须与"收到过 0.0"分得开（见 arrived() 的修 bug 注）。
    // 实时回显那一灶只需当前值（见 SqafDevice::onStream），两灶各持各的。
    std::optional<double> h_, hPrev_; // 方位：当前 / 上一次
    std::optional<double> v_, vPrev_; // 俯仰：当前 / 上一次
};
