#pragma once
#include <array>
#include <cmath>    // lround（角→码）+ abs（判贴近目标）
#include <cstring>  // memcpy（取回官邸交来的滑窗字节）
#include <type_traits> // 按字节搬运 optional 的前提：平凡可拷贝
#include <optional> // 滑窗两格各自可空——"还没收到过"不得冒充"收到过 0"
#include <utility>
#include <QByteArray>
#include <QList>
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel（SqafMoveMeta::target——目标位形）
#include "Device/DeviceBase/SerialProtocol.h"      // PelcoFrame（帧定长 / 命令词长契约）
#include "Device/sqafGMB/SqafConfig.h"  // 型号夹宪法（角度容差 / 任务期时限直读）
#include "Device/GMBCollector.h" // Collector 契约基类 + CollectorLike 钉扣

// ============================================================
// SqafRunSide.h — sqaf 云台型号夹的**运行侧**：收发词汇典 + 运动参数 + 收集器
// （2026-09-05 起规格并入收集器，见 RunBase.h 的 Collector 类注）。
// 官邸单独住 SqafDevice.h——分家理由同 hfnlDAQ / lidarqDAQ：官邸那侧要拖设备栈与状态栏的
// 重依赖（PcapHandle/SerialHandle、图表），运行侧这一簇不必背它，本文件对下只依赖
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
// 用不到的那一轴速度由调用方给 0（各方向键就地写明，见 Sqaf 设备页）。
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
        Angle, // 按角度定位：用 pan / tilt
        Direc, // 按方向连续运动：用 dir + hSpeed/vSpeed
    };

    Mode mode = Mode::Angle; // 标签在前：Angle 那一支可只写 `{.pan = h, .tilt = v}`

    // ── Mode::Angle ──
    // 目标两轴角（云台系，°）。**2026-09-16 由 `PanTiltModel target` 改回两个具名 double**（用户：位形模型是给任务编排的
    // 通用接口，官邸内部不必用它——设备页"前往角度"从前只为发两个数也得先摆一台位形再判空）。位形只在任务接口
    // `target()` / `measured()` 那里现摆。参考系靠字段名说话：本 meta 只在云台系里用，世界角进不来。
    double pan = 0.0;
    double tilt = 0.0;

    // ── Mode::Direc ──
    // **方向是枚举、速度是两个无符号数**——协议本就是这三样（见 SqafVocab::buildMove），
    // UI 那头也本就是八个离散方向键。从前这里存的是"带符号速度向量"，两头的枚举形态
    // 被压进 double 的符号再解回来，白过两道转换；2026-09-04 复原。
    SqafVocab::Direction dir = SqafVocab::Stop;
    quint8 hSpeed = 0; // 水平轴速度（该方向用不到此轴时给 0）
    quint8 vSpeed = 0; // 俯仰轴速度（同上）
};

// ── SqafCollector：一次尝试的收集器（判到位）──────────────────────────────────────
// **解帧与折窗已上移到官邸的常态灶**（2026-09-13 用户裁定）：`SqafDevice::decodeStream` 解一次
// Pelco 应答、攒两轴滑窗，以字节交来四格 std::optional<double>；本类深拷进基类缓冲，按下标取回来判。
// 判到位 = 两轴都静止（当前 == 上一次——设备同源同精度，严格 ==）+ Angle 模式再判贴近目标
// （pan/tilt/angleTol 从 meta/宪法取）。
// [2026-09-04 删] 曾有"按 PelcoFrame::Size 步长切帧"的循环（死码且防错了方向：逐帧折窗会让同批
// 相邻两帧比较、几乎必然相等而误判到位）。解帧如今在官邸，那条教训照样适用于那边。
//
// **判静止分不清"停下了"与"还没起转"**（2026-09-13 用户指出）：两者读数一模一样。滑窗住官邸、
// 跨 run 长寿，新 run 的头几格窗可能全是云台起转前的采样，Direc（方向键连动）模式没有目标判据
// 兜底，就会误判到位。**这没有能证明的判据，只能加保险**：Direc 模式下新斗至少收到
// `SqafConfig::direcMinWindows` 格窗才开始判静止；Angle 模式不设门槛，不在目标上本就不算到位。
// 门槛数的是**格数**，不是"每轴几个出生后的采样"：经、纬应答交替到达时两者等价（4 格 = 两轴各
// 两个采样）；若某根轴长期不来应答，它那一对仍是旧值，保险对它失效——那已是流本身坏了。
// （同日曾让窗带两轴更新序号、首窗作基线，精确判采样新旧；被本条取代——采样再新，也回答不了
// "云台起转了没有"。）
class SqafCollector final : public GMBCollector
{
public:
    explicit SqafCollector(SqafMoveMeta meta) : meta_(std::move(meta)) {}

    // **斗吃的是四格 `std::optional<double>`**（2026-09-13）：官邸在常态灶里攒的两轴滑窗原样按字节
    // 交来，按下标排 [SlotH] 当前水平 / [SlotV] 当前俯仰 / [SlotHPrev] 上一次水平 / [SlotVPrev] 上一次
    // 俯仰（°）。**每格自带"收到过没有"**：官邸每帧都喂、不必攒齐，哪格还空由斗自己判——
    // "上一次必须真的存在"那条（2026-09-10 修的真 bug）遂回到斗里。
    // **不立结构体**（用户裁定）：布局靠这四个下标说话，官邸写、斗读都用它们。
    static constexpr int SlotH = 0, SlotV = 1, SlotHPrev = 2, SlotVPrev = 3;
    // 按字节搬运 optional 的前提：它平凡可拷贝（C++20 起 T 平凡可拷贝则 optional<T> 亦然）。
    // 官邸写与斗读同在一个二进制里，对象表示逐字节一致。
    static_assert(std::is_trivially_copyable_v<std::optional<double>>);

    // [worker] 可变点：吃官邸交来的一格滑窗（解帧与折窗都已在官邸的常态灶里做完）。
    // **到位没有由 settled() 答，本口不答**（皮会再问一次）。
private: // NVI 可变点：派生只实现、不调用（公开的是基类那张非虚的皮 feed）
    void onFeed(const QByteArray &raw) override
    {
        if (raw.size() != static_cast<qsizetype>(sizeof(std::optional<double>) * 4))
            return; // 长度不对：不是官邸交来的那四格
        // **必须深拷**：交来的是官邸成员缓冲的 `fromRawData` 视图，工作线程每帧覆写它；判齐之后
        // 主线程还要读本斗的实测（`worldOf`），存视图就是跨线程读一块正在被写的内存。
        buf_ = QByteArray(raw.constData(), raw.size());
        ++windows_; // 只数长度对的窗：畸形字节不算保险里的一格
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
        if (meta_.mode == SqafMoveMeta::Mode::Direc && windows_ < SqafConfig::direcMinWindows)
            return false; // Direc 的保险：静止可能只是还没起转，先攒够几格再判（见类注）
        // 没收到过 = 四格全空，下面第一条自然挡下。**先判有无再比值**：两格都空时 optional 的 ==
        // 为真，直接拿 optional 互比会把"两次都没收到"判成静止。
        const auto w = readings();
        if (!w[SlotH] || !w[SlotHPrev] || *w[SlotH] != *w[SlotHPrev])
            return false; // 方位：没收够两次 / 两次不等 ⇒ 仍在转
        if (!w[SlotV] || !w[SlotVPrev] || *w[SlotV] != *w[SlotVPrev])
            return false; // 俯仰：同上
        if (meta_.mode == SqafMoveMeta::Mode::Angle &&
            (PanTiltModel::panDistance(*w[SlotH], meta_.pan) >= SqafConfig::angleTol || // 水平环形：跨零取圆周距离
             std::abs(*w[SlotV] - meta_.tilt) >= SqafConfig::angleTol))
            return false; // 停着但不在目标上（未启动/半途）：继续等
        return true;      // 到位
    }


    // ── 型号自定读口：成品是**结构化状态**，不是字节 ──
    // 旧架构曾把 double[4] 经 reinterpret_cast 硬塞成 QByteArray 字节成品交差（takeFrame
    // 时代的形制之债），今直接出位形。
    // **空 = 两轴当前值里还有本次尝试没收到过的，或实测出了位形范围**（不拿 0 补位）。
    [[nodiscard]] std::optional<PanTiltModel> measured() const override
    {
        const auto w = readings();
        if (!w[SlotH] || !w[SlotV])
            return std::nullopt;
        return PanTiltModel::at(*w[SlotH], *w[SlotV]);
    }

    // 本次被命令去的位形。**只有角度定位档有**：方向键连动给的是方向枚举加两轴速度，
    // 没有目标可言，返空。位形在此现摆（任务接口）；两数出了位形范围同样返空。
    [[nodiscard]] std::optional<PanTiltModel> target() const override
    {
        if (meta_.mode != SqafMoveMeta::Mode::Angle)
            return std::nullopt;
        return PanTiltModel::at(meta_.pan, meta_.tilt);
    }

    // ── 指示区：命令 / 时限 / 造下一只（[主]，纯函数纪律）──
    // ── 意图 → 指令（静态；2026-09-16 用户：协程与设备页直发共用一份，不另立类型，意图就是 SqafMoveMeta）──
    // 意图在不在本云台行程内：定位档目标在宪法作动范围内（水平 0~360°、俯仰 0°~90°），方向连动两轴速度不超
    // Pelco-D 上限。造斗（SqafDevice::makeCollector）与设备页直发都先过这一道——组包程序有义务检查数据是否超限。
    [[nodiscard]] static bool withinTravel(const SqafMoveMeta &m)
    {
        if (m.mode == SqafMoveMeta::Mode::Angle)
            return m.pan >= SqafConfig::panMin && m.pan <= SqafConfig::panMax &&
                   m.tilt >= SqafConfig::tiltMin && m.tilt <= SqafConfig::tiltMax;
        return m.hSpeed <= SqafConfig::speedMax && m.vSpeed <= SqafConfig::speedMax;
    }
    // 意图 → 启动指令：按 mode 现场成词（定位双包 / 移动单包）。**不造斗**：设备页直发只要这一份字节。
    // 两支都是**直取 meta 字段下发**：Direc 那支从前要 lround + 符号反推方向，现在 meta 里
    // 存的就是方向枚举与两轴速度，此处零转换。
    [[nodiscard]] static QList<QByteArray> startOf(const SqafMoveMeta &m)
    {
        if (m.mode == SqafMoveMeta::Mode::Angle)
            return {SqafVocab::buildLongitude(m.pan), SqafVocab::buildLatitude(m.tilt)};
        return {SqafVocab::buildMove(m.dir, m.hSpeed, m.vSpeed)};
    }
    // 停机指令：让云台真正停转。
    [[nodiscard]] static QList<QByteArray> stopOf() { return {SqafVocab::buildStop()}; }

    // 启动命令转调 startOf。看门狗换斗重发即原样再发本表。
    [[nodiscard]] QList<QByteArray> buildStart() const override { return startOf(meta_); }
    // 停机命令（打断路发它；覆写基类的空表默认）。
    [[nodiscard]] QList<QByteArray> buildStop() const override { return stopOf(); }
    // 单次尝试时限：本云台统一取宪法常量——到点未到位即换新斗重发（重试是 Device 内政）。
    [[nodiscard]] int timeoutMs() const override { return SqafConfig::expectedDurationMs; }
    // 造下一只：同意图、空滑窗。**只读 const 的 meta_**，故与 worker 的 feed 并发安全。
    [[nodiscard]] std::shared_ptr<GMBCollector> makeSelf() const override
    {
        return std::make_shared<SqafCollector>(meta_);
    }

private:
    // 从基类缓冲取回四格（memcpy：字节缓冲不保证对齐，也不能直接当 optional 对象读）。
    // **没收到过就交四格全空**：缓冲为空时不拷，出生态即"都没收到"，调用方不必另判缓冲空不空。
    [[nodiscard]] std::array<std::optional<double>, 4> readings() const
    {
        std::array<std::optional<double>, 4> w{};
        if (buf_.size() == static_cast<qsizetype>(sizeof(std::optional<double>) * w.size()))
            std::memcpy(w.data(), buf_.constData(), sizeof(std::optional<double>) * w.size());
        return w;
    }

    // ── 指示区（const：出生即定，多线程只读）──
    const SqafMoveMeta meta_; // 本次运动的意图（成命令 / 判到位都以它为参照）
    // ── 收集区（[仅 worker] 可写）──
    // （最近一格滑窗住基类 Collector::buf_：官邸交来后深拷的四格 optional，下标见 Slot*。每格的
    //  空就是"这一格本次还没收到过"，与"收到过 0.0"天然分开。）
    // 本次尝试收到过几格窗（Direc 保险用）。随斗出生为 0，换斗即重来。
    int windows_ = 0;
};
