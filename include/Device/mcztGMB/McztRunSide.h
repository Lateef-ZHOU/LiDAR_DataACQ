#pragma once
#include <cmath>   // std::abs（判贴近目标）
#include <array>
#include <cstring> // std::memcpy（从基类缓冲里取回四格）
#include <type_traits> // 按字节搬运 optional 的前提：平凡可拷贝
#include <optional> // 最近一帧可空——"还没收到过"不得冒充"收到过全零"
#include <QByteArray>
#include <QtEndian>
#include <QtGlobal>
#include "Device/mcztGMB/McztConfig.h" // 型号夹宪法（判到位阈值 / 时限）
#include "Device/mcztGMB/McztVocab.h"  // 协议实现层：帧常量 + AxisCmd + 角速度↔码 + 累加和
#include "Device/GMBCollector.h"                 // Collector 契约基类 + CollectorLike 钉扣

// ============================================================
// McztRunSide.h — MCZT46 电机云台型号夹的**运行侧**：运动参数 + 成帧 + 收集器
// （2026-09-05 起规格并入收集器，见 RunBase.h 的 Collector 类注）。
// 官邸单独住 McztDevice.h（分家理由同族内三家：重依赖只挂官邸一侧）。
//
// **为什么两份 meta 恰是四字段×两轴**：线上那一帧的可变部分正好是 8 个槽位——两个命令字节
// + 两组 {速度, 定位角/扇扫起始角, 扇扫终止角}。两份 meta 用工程量（度、度/秒）表达同样的
// 8 样，buildFrame 遂退成一次纯编码，两边没有第三种中间形态。
// ============================================================

// ── AxisMeta / McztPanMeta / McztTiltMeta：**一轴的意图**，两轴各一份 ────────────────
// （2026-09-11 由平铺 8 字段的 McztMoveMeta 拆开；2026-09-12 由枚举模板改成继承。）
//
// 拆的收益有三，前两条是结构性的：
//   ① **俯仰没有循环档这件事，从运行期降格变成编译期禁止**。从前 `tiltCmdOf` 在成帧时把
//      Rotate 折成 Hold——那是"你可以写错，我替你改对"；如今 `McztTiltMeta` 压根没有
//      `rotate()` 这一口，写错当场编不过。`tiltCmdOf` 及其一整套降格逻辑随之退役。
//   ② **两个轴是两个类型**，`McztCollector(pan, tilt)` 传反了编译器一声不吭这件事不复存在
//      （两者是兄弟，没有互相转换的路；同 GMBCollector / DAQCollector 那一对族标签的判例）。
//   ③ 平铺 8 字段靠 `pan*` / `tilt*` 前缀表达的对称，成了类型本身的对称。
//
// **为何是继承，不是 `AxisMeta<McztAxis>`**（用户裁定 2026-09-12）：初版拿一个两值枚举做非
// 类型模板参数，而**轴数在本层已经是板上钉钉**——协议就这两个轴，既不会扩也不会参数化，那个
// 枚举除了"把两个类型除开"没有第二个用处，是为分型而造的分型器。分两个类名字直接就是两个
// 类型，共享那四个字段与四个读口正是继承的本职；`rotate()` 只写在方位那一边，也就不必再拿
// `requires` 去抓一个本不存在的通用形状。
// （基类无虚函数、不经基类指针删除，故不需虚析构；它纯是**共享实现**的基类，对外的唯一用途
//  是 `axisDone` 那一口的形参类型——那口只读 mode/start，两轴同法。）
//
// **裸构造不公开、公开只具名口**（house pattern：MAC / SO3 / ARPPacket 同判）。这里不是偏好，
// 是**被迫**：Hold / Stop / 告警复位 / 标零 四口全是零参，重载构造根本区分不了它们；而
// `McztPanMeta{5.0}` 这种拼写也说不出"这是循环还是定位"。具名口遂是唯一写得出来的形状。
// 附带好处：**"只填该填的槽"成了构造期的事实**——造出来的对象里，与本模式无关的字段恒是 0，
// 不可能留着上一轮的残值。
//
// **槽位谓词仍然保留**（`usesSpeed/usesStart/usesEnd`）：成帧写零的依据是**协议表**，不是
// "0.0 恰好编成 0"。两者今天结论一致（各 *2Code 都是无偏移线性），但前者是规范、后者是巧合。
class AxisMeta
{
public:
    [[nodiscard]] McztVocab::AxisCmd mode() const noexcept { return mode_; }
    [[nodiscard]] double start() const noexcept { return start_; } // 定位角 / 扇扫起始角
    [[nodiscard]] double end() const noexcept { return end_; }     // 扇扫终止角
    [[nodiscard]] double speed() const noexcept { return speed_; } // °/s

protected:
    // **唯一构造口，且不公开**：没有默认构造（"一个没说要干什么的轴意图"不该存在，要表达
    // 不干预请写 `hold()`）；protected 又令本类只能作为子对象存在。
    explicit AxisMeta(const McztVocab::AxisCmd m, const double s = 0.0, const double e = 0.0,
                      const double v = 0.0)
        : mode_(m), start_(s), end_(e), speed_(v)
    {
    }

private:
    McztVocab::AxisCmd mode_;
    double start_;
    double end_;
    double speed_;
};

// 方位轴：协议七档全有。
class McztPanMeta final : public AxisMeta
{
public:
    [[nodiscard]] static McztPanMeta hold() { return McztPanMeta{McztVocab::AxisCmd::Hold}; }
    [[nodiscard]] static McztPanMeta stop() { return McztPanMeta{McztVocab::AxisCmd::Stop}; }
    [[nodiscard]] static McztPanMeta clearAlarm()
    {
        return McztPanMeta{McztVocab::AxisCmd::ClearAlarm};
    }
    [[nodiscard]] static McztPanMeta setZero() { return McztPanMeta{McztVocab::AxisCmd::SetZero}; }
    [[nodiscard]] static McztPanMeta position(const double deg, const double dps)
    {
        return McztPanMeta{McztVocab::AxisCmd::Position, deg, 0.0, dps};
    }
    [[nodiscard]] static McztPanMeta scan(const double from, const double to, const double dps)
    {
        return McztPanMeta{McztVocab::AxisCmd::Scan, from, to, dps};
    }
    // **只有方位轴有**：协议表的俯仰 00 位留空，物理上也讲得通（俯仰只有 -2°~+92° 一段行程）。
    // 口就写在这个类里，`McztTiltMeta::rotate(...)` 遂是一句编译错误，而不是一次运行期降格。
    [[nodiscard]] static McztPanMeta rotate(const double dps)
    {
        return McztPanMeta{McztVocab::AxisCmd::Rotate, 0.0, 0.0, dps};
    }

protected:
    using AxisMeta::AxisMeta; // 继承构造：访问级随基类（仍是 protected），具名口在类内用得到
};

// 俯仰轴：比方位少一档循环。**少的那一档就是字面上少一个函数**，不靠约束也不靠降格。
class McztTiltMeta final : public AxisMeta
{
public:
    [[nodiscard]] static McztTiltMeta hold() { return McztTiltMeta{McztVocab::AxisCmd::Hold}; }
    [[nodiscard]] static McztTiltMeta stop() { return McztTiltMeta{McztVocab::AxisCmd::Stop}; }
    [[nodiscard]] static McztTiltMeta clearAlarm()
    {
        return McztTiltMeta{McztVocab::AxisCmd::ClearAlarm};
    }
    [[nodiscard]] static McztTiltMeta setZero()
    {
        return McztTiltMeta{McztVocab::AxisCmd::SetZero};
    }
    [[nodiscard]] static McztTiltMeta position(const double deg, const double dps)
    {
        return McztTiltMeta{McztVocab::AxisCmd::Position, deg, 0.0, dps};
    }
    [[nodiscard]] static McztTiltMeta scan(const double from, const double to, const double dps)
    {
        return McztTiltMeta{McztVocab::AxisCmd::Scan, from, to, dps};
    }

protected:
    using AxisMeta::AxisMeta;
};

// ============================================================
// McztCollector — 一次尝试的收集器：上行帧校验 + 语义解析 + 判到位一站。
//
// **进料是裸 UDP 载荷**：PcapHandle::onRX 只拆 UDP 信封（`UDPDatagram(raw).bodyView()`），
// MCZT 自己的帧头/累加和/帧尾没人替本斗查，故校验在此（同族 LidarQCollector 自查魔数的形制）。
//
// **判到位比 sqaf 简单一档**：本协议的上行帧**直接报速度**，不必像 SqafCollector 那样靠相邻
// 两帧的角度差反推——那边"长寿滑窗在新 run 首帧误判到位"的坑，在这里结构性不存在。
//
// 逐轴判据（两轴都满足才算齐）：
//   · Position           —— 速度归零 **且** 角度贴近目标（McztConfig::angleTol）；
//   · Stop               —— 速度归零；
//   · Rotate / Scan      —— **恒不满足**：没有停止条件，只能被取消（用户裁定；协议也报不出
//                           "异常退出"，不做过度设计）；
//   · Hold / 告警复位 / 标零 —— **给自己判真**：本帧没要求这一轴动，它这一半就算交差了。
//     （这一条是"只动一个轴"能成立的前提——另一轴默认 Hold，自判真、不拖累本轴。）
//
// **判据规范（本云台）**：两轴是两个独立维度，**各判各的，最后与真才算到位**。逐轴判据只对
// 本轴那份要求负责，谁也不替整帧下结论；判齐 = panDone && tiltDone。
// ============================================================
class McztCollector final : public GMBCollector
{
public:
    McztCollector(McztPanMeta pan, McztTiltMeta tilt) : pan_(pan), tilt_(tilt) {}

    // [worker] 可变点：吃一口上报。**到位没有由 settled() 答，本口不答**（皮会再问一次）。
private: // NVI 可变点：派生只实现、不调用（公开的是基类那张非虚的皮 feed）
    // **收的不是上行帧**（2026-09-13）：官邸在常态灶里已解过一遍（`McztVocab::decodeUplink`），
    // 交来的是四格 `std::optional<double>` 的字节（与 Sqaf 同形）——本口判长度、深拷进基类缓冲。
    // 长度不对即不认。本卡一帧四量齐全，故交来的四格恒全有值。
    void onFeed(const QByteArray &raw) override
    {
        if (raw.size() != static_cast<qsizetype>(sizeof(std::optional<double>) * 4))
            return; // 长度不对：不是官邸交来的那四格
        // **必须深拷**：交来的是官邸成员缓冲的 `fromRawData` 视图，工作线程每帧覆写它；判齐之后
        // 主线程还要读本斗的实测（`worldOf`），存视图就是跨线程读一块正在被写的内存。
        buf_ = QByteArray(raw.constData(), raw.size());
    }

public: // 恢复：本口之后仍是收集器的公开面

    // 判到位的**全部条件**，写成一处——`feed` 末尾直接返它，`settled()` 也就是它。
    // 于是"收齐了没"全程只有**一个谓词**：feed 的返回值与本口读的是同一份状态。
    // **必须先有一帧**（2026-09-10 修真 bug）：从前实测量是 `double angle_[2] = {}` + 两个
    // 零初始化的速度码，于是"没收到过"与"收到过全零"分不开——而 `Stop` 档判的正是
    // `speedCode == 0`，`Position` 档在目标为 (0°, 0°) 时同样零差。一只**从未进料**的新斗因此
    // 会当场自称到位。收进一格 optional 之后，那一类误判结构性不成立。
    // **两轴是两个独立维度，各判各的，与真才算到位**（本云台的判据规范）。逐轴判据只对
    // "本次 run 对这一轴的要求"负责：Hold / 告警复位 / 标零 那几档给**自己**判真——它判的仍只是
    // 自己那一半，不代表整帧齐了。两个半边合取才是本斗的结论。
    // 不写成 `a && b` 直接返：短路会让另一轴的判据在某些帧上根本不执行，读代码的人容易
    // 误以为"另一轴不参与"。两个具名结果摆出来，两个维度就在字面上。
    [[nodiscard]] bool settled() const noexcept override
    {
        const auto u = readings();
        // **先判"收到过一帧"，而且在逐轴判据之外判**：Hold / 告警复位 / 标零给本轴判空真，不看数据；
        // 若把"有没有数据"交给逐轴判据，两轴都 Hold 的新斗就会在一帧未收时自称到位。本卡一帧四量
        // 齐全，四格全有值即"收到过"。
        if (!u[McztVocab::SlotPan] || !u[McztVocab::SlotTilt] || !u[McztVocab::SlotPanSpeed] ||
            !u[McztVocab::SlotTiltSpeed])
            return false; // 还没收到过任何有效帧：谈不上到位
        const bool panDone = axisDone(pan_, *u[McztVocab::SlotPan], *u[McztVocab::SlotPanSpeed], /*circular=*/true);
        const bool tiltDone = axisDone(tilt_, *u[McztVocab::SlotTilt], *u[McztVocab::SlotTiltSpeed], /*circular=*/false);
        return panDone && tiltDone;
    }


    // ── 型号自定读口：成品是**结构化状态**，不是字节（同 SqafCollector）──
    // **空 = 还没收到过有效帧，或实测出了位形范围**（判到位从不看本口，它读的是下面那格 optional）。
    [[nodiscard]] std::optional<PanTiltModel> measured() const override
    {
        const auto u = readings();
        if (!u[McztVocab::SlotPan] || !u[McztVocab::SlotTilt])
            return std::nullopt;
        return PanTiltModel::at(*u[McztVocab::SlotPan], *u[McztVocab::SlotTilt]);
    }
    // 本次被命令去的位形。**两轴都在定位档才算数**：任一轴在扇扫 / 循环 / 停止 / 空操作，
    // 这一帧就没有单一目标可言，返空。（定位角与扇扫起始角共用 start 槽，故必须先看档位。）
    // 手工造的定位意图若出了位形范围，同样返空——经族口 collectorFor 造的恒在范围内。
    [[nodiscard]] std::optional<PanTiltModel> target() const override
    {
        using McztVocab::AxisCmd;
        if (pan_.mode() != AxisCmd::Position || tilt_.mode() != AxisCmd::Position)
            return std::nullopt;
        return PanTiltModel::at(pan_.start(), tilt_.start());
    }

    // （BIT 状态字读口 `status()` 于 2026-09-13 删除：零调用者，且斗收到的字节里已不带状态字
    //  ——它的去向是单设备窗口，由官邸从原始帧取。）

    // ── 指示区：命令 / 时限 / 造下一只（[主]，纯函数纪律）──
    // 启动命令 = 一帧。**buildFrame 即本口的全部内容**。看门狗换斗重发即原样再发本帧。
    // 两份意图 → 30 字节 UDP 载荷。**静态且公开**：归属在此（只有本斗知道这套意图怎么变成
    // 字节），而静态是因为有两类帧不属于任何一只斗的"本次意图"——`buildStop` 要另一对 meta，
    // 官邸的直发口（告警复位 / 标零）压根不起 run。公开又令字节级探针能直接验成帧。
    //
    // 载荷即整帧：帧头 / 累加和 / 帧尾都是 MCZT 自己的成帧，不是 UDP 的——以太/IP/UDP 那层
    // 信封归 PcapHandle::onTX，两层信封各司其层。
    // 量程钳位在 McztVocab 的各 *2Code 里（发给电机的最后一道闸），此处只管把码放进槽位。
    [[nodiscard]] static QByteArray buildFrame(const McztPanMeta &pm, const McztTiltMeta &tm)
    {
        using namespace McztVocab;
        QByteArray frame(DownSize, '\0'); // 三字节预留区靠这一次零填到位，下面不再碰
        auto *p = reinterpret_cast<quint8 *>(frame.data());

        p[0] = HeadHi;
        p[1] = HeadLo;

        // **不再有降格**：俯仰无 Rotate 这件事已由 `McztTiltMeta` 没有 `rotate()` 在编译期挡下
        // （从前此处调 tiltCmdOf 把 Rotate 折成 Hold，那口已随之退役）。
        const AxisCmd pan = pm.mode();
        const AxisCmd tilt = tm.mode();
        p[DownPanCmdOff] = static_cast<quint8>(pan);
        p[DownTiltCmdOff] = static_cast<quint8>(tilt);

        // 用不到的槽位写零：判据来自**协议表**（哪个命令带哪几个数据），不看 meta 里存了什么。
        // 具名口已保证残值不存在，但担保写零的仍是协议表——规范优先于巧合。
        qToBigEndian<quint16>(usesSpeed(pan) ? PanSpeed2Code(pm.speed()) : quint16{0},
                              p + DownPanSpeedOff);
        qToBigEndian<quint32>(usesStart(pan) ? PanAngle2Code(pm.start()) : quint32{0},
                              p + DownPanAngle1Off);
        qToBigEndian<quint32>(usesEnd(pan) ? PanAngle2Code(pm.end()) : quint32{0},
                              p + DownPanAngle2Off);
        qToBigEndian<quint16>(usesSpeed(tilt) ? TiltSpeed2Code(tm.speed()) : quint16{0},
                              p + DownTiltSpeedOff);
        qToBigEndian<qint32>(usesStart(tilt) ? TiltAngle2Code(tm.start()) : qint32{0},
                             p + DownTiltAngle1Off);
        qToBigEndian<qint32>(usesEnd(tilt) ? TiltAngle2Code(tm.end()) : qint32{0},
                             p + DownTiltAngle2Off);

        // [2,27)：不含帧头、不含自身
        p[DownChecksumOff] = checksum(p + DownPanCmdOff, p + DownChecksumOff);
        p[DownTailOff] = TailHi;
        p[DownTailOff + 1] = TailLo;
        return frame;
    }

    // ── 意图 → 指令（静态；2026-09-16 用户：协程与设备页直发共用一份，不另立类型，意图就是两轴 meta）──
    // 两轴意图在不在本云台行程内（协议量程；只查本档用得到的槽位，依据协议表 usesStart / usesEnd / usesSpeed）。
    // 造斗（McztDevice::makeCollector）与设备页直发都先过这一道——组包程序有义务检查数据是否超限。
    // 成帧时的钳位（McztVocab::*2Code）仍在，那是发给电机的最后一道闸。
    [[nodiscard]] static bool withinTravel(const McztPanMeta &pan, const McztTiltMeta &tilt)
    {
        using namespace McztVocab;
        const auto axisOk = [](const AxisMeta &m, const double angleMin, const double angleMax, const double speedMax)
        {
            const auto angleOk = [&](const double v) { return v >= angleMin && v <= angleMax; };
            return (!usesStart(m.mode()) || angleOk(m.start())) && (!usesEnd(m.mode()) || angleOk(m.end())) &&
                   (!usesSpeed(m.mode()) || (m.speed() >= 0.0 && m.speed() <= speedMax));
        };
        return axisOk(pan, PanAngleMin, PanAngleMax, PanSpeedMax) &&
               axisOk(tilt, TiltAngleMin, TiltAngleMax, TiltSpeedMax);
    }
    // 意图 → 启动指令 / 停机指令。**不造斗**：设备页直发只要这一份字节；本类的 buildStart / buildStop 也只转调它们。
    [[nodiscard]] static QList<QByteArray> startOf(const McztPanMeta &pan, const McztTiltMeta &tilt)
    {
        return {buildFrame(pan, tilt)};
    }
    // 两轴都停（打断路发它）。停一个本就没动的轴无害。
    [[nodiscard]] static QList<QByteArray> stopOf() { return startOf(McztPanMeta::stop(), McztTiltMeta::stop()); }

    [[nodiscard]] QList<QByteArray> buildStart() const override { return startOf(pan_, tilt_); }
    // 停机命令：覆写基类的空表默认。
    [[nodiscard]] QList<QByteArray> buildStop() const override { return stopOf(); }
    // 单次尝试时限。**连续运动直接不设表**（NoWatchdogMs）：扇扫/循环没有停止条件，"卡住"
    // 这件事对它们不成立，起表只会周期性停机重发——是看门狗在制造故障。其余走常规时限
    // （注意那个数按**俯仰 2°/s 的慢轴**定，见 McztConfig）。
    [[nodiscard]] int timeoutMs() const override
    {
        return McztVocab::isContinuous(pan_.mode()) || McztVocab::isContinuous(tilt_.mode())
                   ? NoWatchdogMs
                   : McztConfig::expectedDurationMs;
    }
    // 造下一只：同意图、空实测量。**只读 const 的 meta_**，故与 worker 的 feed 并发安全。
    [[nodiscard]] std::shared_ptr<GMBCollector> makeSelf() const override
    {
        return std::make_shared<McztCollector>(pan_, tilt_);
    }

private:
    // 从基类缓冲取回四格（memcpy：字节缓冲不保证对齐，也不能直接当 optional 对象读）。
    // **没收到过就交四格全空**：缓冲为空时不拷，出生态即"都没收到"，调用方不必另判缓冲空不空。
    [[nodiscard]] std::array<std::optional<double>, 4> readings() const
    {
        std::array<std::optional<double>, 4> u{};
        if (buf_.size() == static_cast<qsizetype>(sizeof(std::optional<double>) * u.size()))
            std::memcpy(u.data(), buf_.constData(), sizeof(std::optional<double>) * u.size());
        return u;
    }
    // 按字节搬运 optional 的前提：它平凡可拷贝（C++20 起 T 平凡可拷贝则 optional<T> 亦然）。
    // 官邸写与斗读同在一个二进制里，对象表示逐字节一致。
    static_assert(std::is_trivially_copyable_v<std::optional<double>>);

    // **单轴判据：只回答"这一轴对它自己那份要求交差了没"**，不越权替整帧下结论——合取在
    // feed 里。**目标取 start 槽**：定位角与扇扫起始角共用它，而扇扫恒不判到位，故此处只有
    // Position 这一支真读它。
    // 形参取**基类引用**：本口只读 mode/start，两轴同法；唯一的分岔是 circular——水平轴是环形一周，
    // 贴近目标要按圆周距离量（2026-09-15 实机：命令 0°、停在 359.97°）。
    [[nodiscard]] static bool axisDone(const AxisMeta &m, const double measured, const double speed,
                                       const bool circular) noexcept
    {
        const McztVocab::AxisCmd mode = m.mode();
        const double target = m.start();
        using McztVocab::AxisCmd;
        switch (mode)
        {
        case AxisCmd::Hold:
        case AxisCmd::ClearAlarm:
        case AxisCmd::SetZero:
            return true; // 空真：本轴没被要求动，不挡另一轴
        case AxisCmd::Stop:
            return speed == 0.0;
        case AxisCmd::Position:
            return speed == 0.0 &&
                   (circular ? PanTiltModel::panDistance(measured, target) : std::abs(measured - target)) <
                       McztConfig::angleTol;
        case AxisCmd::Rotate:
        case AxisCmd::Scan:
            return false; // 无停止条件，只能被取消
        }
        return false; // 穷尽之外：不认（枚举被扩时宁可不判齐，也不误判）
    }

    // 本次运动的意图，**按轴分家**（判到位以它们为参照）。两个类型不同，传反了编译不过。
    const McztPanMeta pan_;
    const McztTiltMeta tilt_;
    // （最近一帧的四格 optional 住基类 Collector::buf_：官邸交来后深拷，下标见 McztVocab::Slot*。
    //  **四格全空 = 还没收到过任何有效帧**——本卡一帧四量齐全，四格要么全有要么全空。
    //  **不设滑窗**：速度是设备直报的，不必反推。）
};
