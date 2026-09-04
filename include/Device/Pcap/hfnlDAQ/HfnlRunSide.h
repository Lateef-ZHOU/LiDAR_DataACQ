#pragma once
#include <utility>
#include <QByteArray>
#include <QDateTime>       // 判齐那一拍盖 frameTime
#include <QList>
#include <QtGlobal>        // quint64（谱元素字节）/ qint64 + Q_INT64_C（3D 值域上界）
#include "Device/Acq/AcqMeta.h" // AcqMeta（族级采集上下文——斗与规格各持一份值）
#include "Device/RunBase.h"      // Collector / RunSpec 两契约基类

// ============================================================
// HfnlRunSide.h — 国实卡型号夹的**运行侧**：常量店 + 收集器 + 规格。
// 文件名不叫 Config：Config 该是纯常量店（同族 SqafConfig.h 那样），而本文件还装着两个有
// 行为的类；名随其实。内部的 `namespace HfnlConfig` 保持原名——那一段确实只是常量店。
// 夹内皆可读、夹外不可及（UI 型号页直读常量者除外：DAQDock / RUNDock）。
// 名字带型号前缀而非裸"DeviceConfig"：装配根同 TU 包含多家设备头，裸名 namespace 会静默
// 合并撞名。
//
// **为什么这三样在一起**：HfnlSpec 造 HfnlCollector，两者又都持一份 AcqMeta，本就咬合成
// 一簇；而常量（判齐阈值 / 谱维度）正是这一簇的取材处。**采集上下文 AcqMeta 已不在此处**
// ——2026-09-04 归位采集卡共同语言层 Device/Acq/AcqMeta.h（LidarQ 也要同一份上下文了，见该
// 文件头注）；本卡独有的运行参数 durationSec 未跟去，下沉成 HfnlSpec 自己的构造参数。
// **为什么官邸不在这儿**：HfnlDevice 值持有 HfnlProcessor（重依赖：图表 + 3D + 落盘），而
// HfnlProcessor 与 HfnlSaver 反过来要运行侧的完整定义——若运行侧几件跟官邸同住，
// 就成了 官邸↔处理器 互相 include 的环（`#pragma once` 下先进者的后半段被跳过，正好是对方
// 要的那半）。整簇与官邸分家，处理器那条重依赖遂只挂在官邸一侧，环自然不成立。
// 本文件对下只依赖 RunBase.h / Acq/AcqMeta.h / Qt，是型号夹里的叶子。
// ============================================================
namespace HfnlConfig {
    // ── 谱矩阵维度 + 帧内偏移（以 quint64 元素计）────────────────
    static constexpr int homSpecDbin = 80;
    static constexpr int homSpecFreq = 160;
    static constexpr int cdlSpecDbin = 400;
    static constexpr int cdlSpecFreq = 80;
    static constexpr int homSpecElement = homSpecDbin * homSpecFreq;
    static constexpr int cdlSpecElement = cdlSpecDbin * cdlSpecFreq;
    static constexpr int allSpecElement = homSpecElement + cdlSpecElement;
    static constexpr int homSpecElementIndex = 0;
    static constexpr int cdlSpecElementIndex = homSpecElementIndex + homSpecElement;

    // ── 物理换算（频率 → 风速、距离门 → 距离）────────────────────
    static constexpr double homFreq2WsSlope = 500. / 1024. * 1.55 / 2.;
    static constexpr double cdlFreq2WsSlope = 500. / 512. * 1.55 / 2.;
    static constexpr double homFreq2WsIntercept = -homSpecFreq * homFreq2WsSlope / 2.;
    static constexpr double cdlFreq2WsIntercept = -cdlSpecFreq * cdlFreq2WsSlope / 2.;
    static constexpr double homDBinDist = 150.;
    static constexpr double cdlDBinDist = 60.;

    // ── 包载荷字节结构（"UDP Packet 内部的样子"）────────────────
    // udpPacketByte 是 UDP 传输级常量（"UDP 这个层次"，本属接收层）；此处仅为算包数暂放，
    // 且包数目前无消费者（reassembly 未实现），待接收层落地时下沉。
    static constexpr int udpPacketByte = 1024;
    static constexpr int elementByte = sizeof(quint64);
    static constexpr int homSpecByte = elementByte * homSpecElement;
    static constexpr int cdlSpecByte = elementByte * cdlSpecElement;
    static constexpr int allSpecByte = homSpecByte + cdlSpecByte;
    static constexpr int homSpecPacket = homSpecByte / udpPacketByte;
    static constexpr int cdlSpecPacket = cdlSpecByte / udpPacketByte;
    static constexpr int allSpecPacket = homSpecPacket + cdlSpecPacket;

    // ── 采集参数默认值/范围（高层协议随卡走——原 AppConfig::DAQAcqer 解散后一路
    //    HfnlTask::k* 暂住，现随官邸模式归店）──
    static constexpr int gainDefault = 35;
    static constexpr int gainMin = 0;
    static constexpr int gainMax = 100; // 范围待确认
    static constexpr int maxValueDefault = 65535;
    static constexpr int maxValueMin = 0;
    static constexpr int maxValueMax = 65535;
    static constexpr int durationDefault = 1; // FFT 累计时间（秒）
    static constexpr int durationMin = 1;
    static constexpr int durationMax = 3600; // 范围待确认

    // ── 绘图显示范围（随卡走；原 AppConfig::PLT3D*/PLT2D*——AppConfig 不再为型号内参数负责）──
    // 3D 功率谱值域：HOM 像素 = I²+Q²（I/Q 各 21bit）物理最大 ≈ 8.8×10¹²，CDL 像素 42bit
    // ≈ 4.4×10¹²——valMax 统一取整数上界 10¹³；轴量程即谱维度（0..dbin / 0..freq），直取帧常量。
    static constexpr qint64 plt3dValMin = 0;
    static constexpr qint64 plt3dValMax = Q_INT64_C(9999999999999);
    // 2D 风速|CNR：Dist 上限 = 门数 × 门距；WS ±60 m/s、CNR ±25 dB 为物理范围（两通道同）。
    static constexpr int plt2dDistMin = 0;
    static constexpr int plt2dHomDistMax = homSpecDbin * homDBinDist; // 80 × 150 m = 12000
    static constexpr int plt2dCdlDistMax = cdlSpecDbin * cdlDBinDist; // 400 × 60 m = 24000
    static constexpr int plt2dWsMin = -60;
    static constexpr int plt2dWsMax = 60;
    static constexpr int plt2dCnrMin = -25;
    static constexpr int plt2dCnrMax = 25;
    // 风羽图时间窗容量（≈24h @ 10s/列）。
    static constexpr int barbMaxColumns = 8640;
} // namespace HfnlConfig

// ── HfnlCollector：一次尝试的收集器（一斗 = 一次尝试，超时换斗即天生干净）──────────
// 料斗住在斗里（本型号无跨包状态成员，也无需要跨尝试存活的物理量——对照 SqafCollector 的
// 滑窗注记）：
//   · 空斗 = 该从头收（新尝试天生空斗），首包 reserve 即"已初始化"——写数据与置位是同一
//     个动作；换斗即换料斗，上一轮残留脏不到下一轮；
//   · 上轮残包若仍在路上会喂进新斗，判齐对此的鲁棒性系本官邸内政 [首建观察点；根治见
//     HfnlSpec::buildStop 的 TODO]；
//   · 斗是值语义 QByteArray（[仅 worker] 独占故免 shared 壳），判齐时 move 掏斗即成品。
class HfnlCollector final : public Collector
{
public:
    // meta 值拷一份（本斗的盖章底稿）。**本斗不认识任何消费者**——投帧归官邸，见
    // HfnlDevice::onCollected。
    // 料斗容量构造期一次备齐：斗是 per-attempt 的，**构造本身就是"这轮从头收"**，故不必再
    // 用"斗空不空"去问一遍（那是收集器还长寿时的残留判断，每包白跑一次）。
    explicit HfnlCollector(AcqMeta meta) : meta_(std::move(meta))
    {
        buf_.reserve(HfnlConfig::allSpecByte);
    }

    // [worker] 进料 + 判齐一口：攒够宪法 allSpecByte 即齐。判齐那一拍只做一件事——**盖帧
    // 时刻**（此刻 = 帧完成时刻，落盘文件名用；本处是观察到"齐"的第一现场，故章由本斗盖，
    // 不留给下游"别忘了盖"的坑）。
    // **不掏斗**：从前判齐时 move 出一份 frame_，图的是"掏空即此后不再收"——可那件事结构上
    // 发生不了：判齐即 Device CAS 摘桩，worker 此后再不会喂这只斗（见 dispatch_ 注："CAS
    // 一次性 ⇒ 同斗恒至多一次投递"）。既然如此，成品就是料斗本身，不必再存第二份账。
    // 消费（投处理器）**不在此处**：本斗只管攒料判齐，收齐了由 Device 在 worker 上虚派发给
    // 官邸（onCollected），官邸再去喂自己的处理器——层序是"官邸喂处理器"。
    bool feed(const QByteArray &raw) override
    {
        buf_.append(raw);
        if (buf_.size() < HfnlConfig::allSpecByte)
            return false; // 未攒够：继续收
        meta_.frameTime = QDateTime::currentDateTime(); // 盖章：此刻 = 帧完成时刻
        return true; // 齐了：Device 随即虚派发 onCollected、CAS 摘桩、投递交付
    }

    // ── 型号自定读口（契约里没有取件口：成品形制是型号知识）──
    // **凑齐与否由料斗自答**：齐了给成品，没齐给空——不设第二个成员记"齐没齐"。返值而非
    // const&：没齐那支是空的临时量；QByteArray 隐式共享，齐的那支只递引用计数、零深拷。
    // 正常通路上恒是齐的（onCollected 只在判齐后调，交付份额只在判齐后存在），空那一支是
    // 诚实兜底，不是常态。
    [[nodiscard]] QByteArray frame() const
    {
        return buf_.size() >= HfnlConfig::allSpecByte ? buf_ : QByteArray{};
    }
    // 已盖章的采集意图（frameTime 在判齐那一拍写定）——落盘文件名 / 图表时间轴取它。
    [[nodiscard]] const AcqMeta &meta() const noexcept { return meta_; }

private:
    AcqMeta meta_; // 盖章底稿（[主] 造斗时定，[worker] 判齐时补 frameTime，此后只读）
    QByteArray buf_;   // [仅 worker] 料斗即成品（攒齐那一刻它就是帧，见 frame()）
};

// ── HfnlSpec：一次 run 的采集参数（[主] const、随 run 长持）────────────────────────
class HfnlSpec final : public RunSpec<HfnlCollector>
{
public:
    // 两件分开收：meta 是**族级采集上下文**（这一帧从哪来，原样传给斗去盖章），durationSec 是
    // **本卡独有的运行参数**（时限的唯一来源）。从前 durationSec 混住 meta 里，随 AcqMeta 归位
    // 族根时下沉至此——同族的国耀卡是常发流、时限取常量，没有"采集时长"这回事，它若留在族级
    // 结构里就是一个某张卡永远填不出的字段（"族级身份被强加"的老病，见 AcqMeta.h 头注）。
    HfnlSpec(AcqMeta meta, const int durationSec)
        : meta_(std::move(meta)), durationSec_(durationSec) {}

    // 启动命令：p0/p1 固定双包，与 meta 无关（国耀常发流则返空表）。看门狗换斗重发即再发本双包
    // （对齐 V6 RestartReceive 语义）。
    [[nodiscard]] QList<QByteArray> buildStart() const override { return acqCommands(); }

    // 停机命令不覆写（基类默认空表 = 无停机协议，连发口零次循环 no-op）：数采硬件暂无 abort
    // 字节协议。
    // TODO: 硬件支持后 override buildStop——解决"上次采集尾巴混进下次"的重入。

    // 单次尝试时限 = 采集时长 + 2s 余量：到点未齐即换新斗重发（重试是 Device 内政，不出协程）。
    [[nodiscard]] int timeoutMs() const override { return (durationSec_ + 2) * 1000; }

    // 造斗：每次尝试一只新的（料斗天生干净）。斗不吃处理器——消费落点在官邸。
    [[nodiscard]] HfnlCollector makeCollector() const override { return HfnlCollector{meta_}; }

private:
    // ── 采集启动命令（p0/p1 双包）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义
    // 未逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——全信封由
    // PcapHandle::onTX 组包。
    [[nodiscard]] static QList<QByteArray> acqCommands()
    {
        static constexpr quint8 p0[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        static constexpr quint8 p1[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        return {QByteArray::fromRawData(reinterpret_cast<const char *>(p0), sizeof p0),
                QByteArray::fromRawData(reinterpret_cast<const char *>(p1), sizeof p1)}; // 静态存储期，零拷贝视图安全
    }

    const AcqMeta meta_;   // 本 run 的采集上下文（族级形制，UI/编排层给）
    const int durationSec_; // 本卡独有的运行参数：采集时长（s）——时限是它的衍生物
};
