#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QtGlobal> // quint64（ElementByte = sizeof(quint64)）
#include "Device/Pcap/PcapTask.h" // 族基 PcapTask / PcapResult（一台 Device 一种 Task 的收口点）

// ============================================================
// HfnlTask.h — 国实卡任务 + 采集帧数据定义（一文件；随采集卡走的高层协议整体收在此）
//
// 派生族基 PcapTask（原名 PcapTask 时代本类即族唯一成员；2026-07-06 随 B 方案设备侧落地
// 具名化）：durationSec / 完成看门狗在族基，本类只带国实卡专属——帧定义（谱矩阵维度 /
// 帧内偏移 / 物理换算 / 包字节结构）、p0/p1 启动双包、0xAA 参数词汇、判齐阈值。
// 换卡 = 平行新增 LidarQTask（族基收口，Device/RUNManager 全不动）。
// 底层协议（IP/UDP/ARP）是传输，与卡无关，住 Device/Pcap/PcapProtocol.h。
//
// 消费者：HfnlResult 判帧齐（allSpecByte）、FrameProcessor 抽谱/算风、绘图层按谱维定尺。
// 注：udpPacketByte 是 UDP 传输级常量（"UDP 这个层次"，本属 Device/Handle/Session）；此处仅为算包数暂
// 放，且包数目前无消费者（reassembly 未实现），待接收层落地时下沉。
// ============================================================

// ============================================================
// HfnlResult — 国实卡原始帧（worker 填、主线程接管）：裸累积，判齐 = 攒够 allSpecByte
// ============================================================
class HfnlResult final : public PcapResult
{
public:
    HfnlResult(); // 定义在 HfnlTask 后（预留量取其帧常量）

private:
    void doFeed(const QByteArray &data) override { append(data); }

    [[nodiscard]] bool checkComplete() const override; // 定义在 HfnlTask 后（判齐阈值取其帧常量）
};
Q_DECLARE_METATYPE(HfnlResult *)

// ============================================================
// HfnlTask — 国实卡任务 + 帧数据常量（编译期固定）
// ============================================================
class HfnlTask final : public PcapTask
{
public:

    // ── 谱矩阵维度 + 帧内偏移 ────────────────────────────────────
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
    static constexpr int udpPacketByte = 1024; // UDP 传输级：单包载荷字节（待下沉接收层）
    static constexpr int ElementByte = sizeof(quint64);
    static constexpr int homSpecByte = ElementByte * homSpecElement;
    static constexpr int cdlSpecByte = ElementByte * cdlSpecElement;
    static constexpr int allSpecByte = homSpecByte + cdlSpecByte;
    static constexpr int homSpecPacket = homSpecByte / udpPacketByte;
    static constexpr int cdlSpecPacket = cdlSpecByte / udpPacketByte;
    static constexpr int allSpecPacket = homSpecPacket + cdlSpecPacket;

    // ── 采集参数默认值/范围（高层协议随卡走：UI 直接取用，不经 AppConfig→AppWindow 下发——
    //    原 AppConfig::DAQAcqer 已解散并入此处）──
    static constexpr int kGainDefault = 35;
    static constexpr int kGainMin = 0;
    static constexpr int kGainMax = 100; // 范围待确认
    static constexpr int kMaxValueDefault = 65535;
    static constexpr int kMaxValueMin = 0;
    static constexpr int kMaxValueMax = 65535;
    static constexpr int kDurationDefault = 1; // FFT 累计时间（秒）
    static constexpr int kDurationMin = 1;
    static constexpr int kDurationMax = 3600; // 范围待确认

    // ── 绘图显示范围（随卡走；原 AppConfig::PLT3D*/PLT2D*——AppConfig 不再为型号内参数负责）──
    // 纯数值放本类（型号夹最底层文件，零图表类型依赖）；FrameProcessor 构图时把它们装配成
    // VTK3DConfig / 各 ChartWidget 基类的 ctor 实参——基类 + 传参创建实例，图表层对型号零认知。
    // 3D 功率谱值域：HOM 像素 = I²+Q²（I/Q 各 21bit）物理最大 ≈ 8.8×10¹²，CDL 像素 42bit
    // ≈ 4.4×10¹²——valMax 统一取整数上界 10¹³；轴量程即谱维度（0..dbin / 0..freq），直取帧常量。
    static constexpr qint64 kPlt3dValMin = 0;
    static constexpr qint64 kPlt3dValMax = Q_INT64_C(9999999999999);
    // 2D 风速|CNR：Dist 上限 = 门数 × 门距；WS ±60 m/s、CNR ±25 dB 为物理范围（两通道同）。
    static constexpr int kPlt2dDistMin = 0;
    static constexpr int kPlt2dHomDistMax = homSpecDbin * homDBinDist; // 80 × 150 m = 12000
    static constexpr int kPlt2dCdlDistMax = cdlSpecDbin * cdlDBinDist; // 400 × 60 m = 24000
    static constexpr int kPlt2dWsMin = -60;
    static constexpr int kPlt2dWsMax = 60;
    static constexpr int kPlt2dCnrMin = -25;
    static constexpr int kPlt2dCnrMax = 25;
    // 风羽图时间窗容量（≈24h @ 10s/列）。
    static constexpr int kBarbMaxColumns = 8640;

    // durationSec / 完成看门狗 expectedDurationMs 在族基 PcapTask（跨卡共有的采集语义）。
    explicit HfnlTask(const int sec) : PcapTask(sec) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        // DAQ 采集启动：p0/p1 双包。字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive
        // （现场标定的魔法字节，含义未逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。
        // 此处只出 payload——UDP 信封由会话的 PcapProtocol::wrap 在 pacSend 时上（V6 版靠单例抓
        // MAC/IP/端口现场拼完整帧，Task 拿不到会话参数，故长期搁置为 TODO；pacSend 落地后解禁）。
        // 超时重发（onResendTimeout）重发本双包，对齐 V6 RestartReceive 的语义。
        static constexpr quint8 p0[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        static constexpr quint8 p1[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        return {QByteArray(reinterpret_cast<const char *>(p0), sizeof p0),
                QByteArray(reinterpret_cast<const char *>(p1), sizeof p1)};
    }

    // 族基虚工厂的国实实现：裸累积结果（判齐 = allSpecByte）。
    [[nodiscard]] std::unique_ptr<PcapResult> makeResult() const override
    {
        return std::make_unique<HfnlResult>();
    }

    // ── TX 参数词汇（0xAA 参数帧 payload）：与 p0/p1 启动包同属这张卡的规范，词典不撕两处
    //    （原挂 PcapDevice——型号知识误住链路层，换卡本不该动 Device/Pcap 机制件）。DAQDock 取词后经
    //    handle().send（pacSend）下发，以太/IP/UDP 信封由会话的 PcapProtocol::wrap 上。
    //    对仗 GMB 侧：SerialProtocol::build* 之于 GMBDock。──
    [[nodiscard]] static QByteArray buildParamsGain(const quint16 gain)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x02));
        p.append(static_cast<char>(gain >> 8 & 0xFF));
        p.append(static_cast<char>(gain & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsMaxValue(const quint16 maxValue)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x03));
        p.append(static_cast<char>(maxValue >> 8 & 0xFF));
        p.append(static_cast<char>(maxValue & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsDuration(const quint16 durationSec)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x04));
        p.append(static_cast<char>(durationSec >> 8 & 0xFF));
        p.append(static_cast<char>(durationSec & 0xFF));
        return p;
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override 设备层 buildStopCommand（用基类默认空）。
    // TODO: 硬件支持后在 PcapDevice::buildStopCommand override——解决"上次采集尾巴混进下次"的重入。
};

// HfnlResult 用到 HfnlTask 的帧常量，而 HfnlTask : TaskBase<HfnlResult> 又要求 HfnlResult 先完整——
// 故 HfnlResult 类体在前、这两个函数体在后（类外 inline），声明序与依赖序各得其所。
inline HfnlResult::HfnlResult() { reserve(HfnlTask::allSpecByte); }
inline bool HfnlResult::checkComplete() const { return size() >= HfnlTask::allSpecByte; }
