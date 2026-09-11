#pragma once
#include <cmath>   // std::abs（判贴近目标）
#include <optional> // 最近一帧可空——"还没收到过"不得冒充"收到过全零"
#include <utility>  // std::move
#include <QByteArray>
#include <QtEndian>
#include <QtGlobal>
#include "Algorithm/SO3.h" // Actuation（实测作动量读口）
#include "Device/mcztGMB/McztConfig.h" // 型号夹宪法（判到位阈值 / 时限）
#include "Device/mcztGMB/McztVocab.h"  // 协议实现层：帧常量 + AxisCmd + 角速度↔码 + 累加和
#include "Device/GMBCollector.h"                 // Collector 契约基类 + CollectorLike 钉扣

// ============================================================
// McztRunSide.h — MCZT46 电机云台型号夹的**运行侧**：运动参数 + 成帧 + 收集器
// （2026-09-05 起规格并入收集器，见 RunBase.h 的 Collector 类注）。
// 官邸单独住 McztDevice.h（分家理由同族内三家：重依赖只挂官邸一侧）。
//
// **为什么 meta 恰是 8 个字段**：线上那一帧的可变部分正好是 8 个槽位——两个命令字节 + 两组
// {速度, 定位角/扇扫起始角, 扇扫终止角}。meta 用工程量（度、度/秒）表达同样的 8 样，
// buildFrame 遂退成一次纯编码，两边没有第三种中间形态。
// ============================================================

// ── McztMoveMeta：一次云台运动的运行参数（唯一事实源）──────────────────────────
// 两轴对称的两组 {模式, 起始角, 终止角, 速度}。**协程只表达意图**，命令由 buildFrame 就地
// 衍生、判到位由收集器以它为参照（形制承自 SqafMoveMeta，只是这台云台的形态多了扇扫与循环，
// 用"两态 Mode + 各态自己的字段"已经装不下，遂改成两轴同形的平铺）。
//
// **两轴默认都是 Hold**（协议 04 位 = 空操作）：只想动一个轴，就只写那一组字段，另一轴不被
// 本帧干预。这也是 `McztMoveMeta{}` 的含义——一帧什么都不做。
//
// **与模式无关的字段会被成帧丢弃**：buildFrame 按 McztVocab::usesSpeed/usesStart/usesEnd 决定
// 哪几个槽位真写、其余写零。故"Stop 模式却留着上一轮的角度值"这类残留漏不到线上，同一个
// 模式恒出同一串字节。（这一条是 PanCommand/TiltCommand 两个类被裁撤时留下的不变量——那两
// 个类除了"只填该填的槽位"没有别的内容，把这件事下沉进成帧后它们就是纯转发皮了。）
struct McztMoveMeta
{
    // ── 方位轴 ──
    McztVocab::AxisCmd panMode = McztVocab::AxisCmd::Hold;
    double panStart = 0.0; // 定位角 / 扇扫起始角（°，0~360）
    double panEnd = 0.0;   // 扇扫终止角（°，0~360）
    double panSpeed = 0.0; // °/s（0~40）

    // ── 俯仰轴 ──（无 Rotate 档：给了会被 McztVocab::tiltCmdOf 折成 Hold）
    McztVocab::AxisCmd tiltMode = McztVocab::AxisCmd::Hold;
    double tiltStart = 0.0; // 定位角 / 扇扫起始角（°，-2~+92）
    double tiltEnd = 0.0;   // 扇扫终止角（°，-2~+92）
    double tiltSpeed = 0.0; // °/s（0~2）
};

// ── buildFrame：McztMoveMeta → 30 字节 UDP 载荷 ────────────────────────────────
// 载荷即整帧：帧头 / 累加和 / 帧尾都是 MCZT 自己的成帧，不是 UDP 的——以太/IP/UDP 那层信封
// 归 PcapHandle::onTX，两层信封各司其层。
// 量程钳位在 McztVocab 的各 *2Code 里（发给电机的最后一道闸），此处只管把码放进槽位。
// **本函数即 McztCollector::buildStart 的全部内容**；留作具名自由函数是为了能被字节级探针
// 直接验（不必先立一个斗才测得了成帧）。
[[nodiscard]] inline QByteArray buildFrame(const McztMoveMeta &m)
{
    using namespace McztVocab;
    QByteArray frame(DownSize, '\0'); // 三字节预留区靠这一次零填到位，下面不再碰
    auto *p = reinterpret_cast<quint8 *>(frame.data());

    p[0] = HeadHi;
    p[1] = HeadLo;

    const AxisCmd pan = m.panMode;
    const AxisCmd tilt = tiltCmdOf(m.tiltMode); // 俯仰无 Rotate，折成 Hold（见该函数注）
    p[DownPanCmdOff] = static_cast<quint8>(pan);
    p[DownTiltCmdOff] = static_cast<quint8>(tilt);

    // 用不到的槽位写零：判据来自协议表（哪个命令带哪几个数据），不看 meta 里存了什么。
    qToBigEndian<quint16>(usesSpeed(pan) ? PanSpeed2Code(m.panSpeed) : quint16{0}, p + DownPanSpeedOff);
    qToBigEndian<quint32>(usesStart(pan) ? PanAngle2Code(m.panStart) : quint32{0}, p + DownPanAngle1Off);
    qToBigEndian<quint32>(usesEnd(pan) ? PanAngle2Code(m.panEnd) : quint32{0}, p + DownPanAngle2Off);
    qToBigEndian<quint16>(usesSpeed(tilt) ? TiltSpeed2Code(m.tiltSpeed) : quint16{0}, p + DownTiltSpeedOff);
    qToBigEndian<qint32>(usesStart(tilt) ? TiltAngle2Code(m.tiltStart) : qint32{0}, p + DownTiltAngle1Off);
    qToBigEndian<qint32>(usesEnd(tilt) ? TiltAngle2Code(m.tiltEnd) : qint32{0}, p + DownTiltAngle2Off);

    p[DownChecksumOff] = checksum(p + DownPanCmdOff, p + DownChecksumOff); // [2,27)：不含帧头、不含自身
    p[DownTailOff] = TailHi;
    p[DownTailOff + 1] = TailLo;
    return frame;
}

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
//   · Position           —— 速度码归零 **且** 角度贴近目标（McztConfig::angleTol）；
//   · Stop               —— 速度码归零；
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
    explicit McztCollector(McztMoveMeta meta) : meta_(std::move(meta)) {}

    // [worker] 可变点：吃一口上报。**到位没有由 settled() 答，本口不答**（皮会再问一次）。
private: // NVI 可变点：派生只实现、不调用（公开的是基类那张非虚的皮 feed）
    void onFeed(const QByteArray &raw) override
    {
        using namespace McztVocab;
        if (raw.size() != UpSize)
            return; // 长度不对：不认
        const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
        if (p[0] != HeadHi || p[1] != HeadLo)
            return; // 帧头不对：不认
        if (p[UpTailOff] != TailHi || p[UpTailOff + 1] != TailLo)
            return; // 帧尾不对：不认
        if (p[UpChecksumOff] != checksum(p + UpStatusOff, p + UpChecksumOff))
            return; // 累加和不符：不认（[2,17)——不含帧头帧尾、不含自身）

        last_ = Report{.status = qFromBigEndian<quint16>(p + UpStatusOff),
                       .panSpeedCode = qFromBigEndian<quint16>(p + UpPanSpeedOff),
                       .tiltSpeedCode = qFromBigEndian<quint16>(p + UpTiltSpeedOff),
                       .pan = Code2PanAngle(qFromBigEndian<quint32>(p + UpPanAngleOff)),
                       .tilt = Code2TiltAngle(qFromBigEndian<qint32>(p + UpTiltAngleOff))};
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
        if (!last_)
            return false; // 还没收到过任何有效帧：谈不上到位
        const bool panDone = axisDone(meta_.panMode, meta_.panStart, last_->pan, last_->panSpeedCode);
        const bool tiltDone = axisDone(McztVocab::tiltCmdOf(meta_.tiltMode), meta_.tiltStart,
                                       last_->tilt, last_->tiltSpeedCode);
        return panDone && tiltDone;
    }


    // ── 型号自定读口：成品是**结构化状态**，不是字节（同 SqafCollector）──
    // **只在 settled() 之后有意义**：没收到过就交 0，那是占位不是读数（判到位从不看本口，
    // 它读的是下面那格 optional）。
    [[nodiscard]] Actuation measured() const override
    {
        return last_ ? Actuation{last_->pan, last_->tilt} : Actuation{0.0, 0.0};
    }
    // 最近一帧的 BIT 状态字（故障/限位/告警；位义见 McztVocab::Status）。没收到过即 0。
    [[nodiscard]] quint16 status() const noexcept { return last_ ? last_->status : quint16{0}; }

    // ── 指示区：命令 / 时限 / 造下一只（[主]，纯函数纪律）──
    // 启动命令 = 一帧。**buildFrame 即本口的全部内容**（成帧留作具名函数是为了能被字节级
    // 探针直接验，见其注）。看门狗换斗重发即原样再发本帧。
    [[nodiscard]] QList<QByteArray> buildStart() const override { return {buildFrame(meta_)}; }
    // 停机命令：两轴都停（打断路发它）。停一个本就没动的轴无害。覆写基类的空表默认。
    [[nodiscard]] QList<QByteArray> buildStop() const override
    {
        return {buildFrame({.panMode = McztVocab::AxisCmd::Stop, .tiltMode = McztVocab::AxisCmd::Stop})};
    }
    // 单次尝试时限。**连续运动直接不设表**（NoWatchdogMs）：扇扫/循环没有停止条件，"卡住"
    // 这件事对它们不成立，起表只会周期性停机重发——是看门狗在制造故障。其余走常规时限
    // （注意那个数按**俯仰 2°/s 的慢轴**定，见 McztConfig）。
    [[nodiscard]] int timeoutMs() const override
    {
        return McztVocab::isContinuous(meta_.panMode) || McztVocab::isContinuous(meta_.tiltMode)
                   ? NoWatchdogMs
                   : McztConfig::expectedDurationMs;
    }
    // 造下一只：同意图、空实测量。**只读 const 的 meta_**，故与 worker 的 feed 并发安全。
    [[nodiscard]] std::shared_ptr<McztCollector> makeSelf() const
    {
        return std::make_shared<McztCollector>(meta_);
    }

private:
    // **单轴判据：只回答"这一轴对它自己那份要求交差了没"**，不越权替整帧下结论——合取在
    // feed 里。**目标取 start 槽**：定位角与扇扫起始角共用它，而扇扫恒不判到位，故此处只有
    // Position 这一支真读它。
    [[nodiscard]] static bool axisDone(const McztVocab::AxisCmd mode, const double target,
                                       const double measured, const quint16 speedCode) noexcept
    {
        using McztVocab::AxisCmd;
        switch (mode)
        {
        case AxisCmd::Hold:
        case AxisCmd::ClearAlarm:
        case AxisCmd::SetZero:
            return true; // 空真：本轴没被要求动，不挡另一轴
        case AxisCmd::Stop:
            return speedCode == 0;
        case AxisCmd::Position:
            return speedCode == 0 && std::abs(measured - target) < McztConfig::angleTol;
        case AxisCmd::Rotate:
        case AxisCmd::Scan:
            return false; // 无停止条件，只能被取消
        }
        return false; // 穷尽之外：不认（枚举被扩时宁可不判齐，也不误判）
    }

    // 一帧上报的全部内容。**五个字段同生同灭**（同一帧解出来的），故收成一格而不是五个平行
    // 成员——"这一帧存不存在"于是只有一个答案，不必让五个零值各自去装"我还没被写过"。
    struct Report
    {
        quint16 status = 0;        // BIT 状态字
        quint16 panSpeedCode = 0;  // 设备码，判"停没停"只看是不是 0，不必转工程量
        quint16 tiltSpeedCode = 0;
        double pan = 0.0;          // 方位角（°）
        double tilt = 0.0;         // 俯仰角（°）
    };

    const McztMoveMeta meta_; // 本次运动的意图（判到位以它为参照）
    // [仅 worker] 最近一帧的上报；**空 = 还没收到过任何有效帧**。**不设滑窗**：速度是设备直报
    // 的，不必反推。
    std::optional<Report> last_;
};
