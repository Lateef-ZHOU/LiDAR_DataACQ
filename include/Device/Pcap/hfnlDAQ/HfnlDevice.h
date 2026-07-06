#pragma once
#include <memory>
#include <QByteArray>
#include <QDateTime> // currentDateTime（submitFrame 的帧时刻）
#include <QList>
#include <QtGlobal> // quint64（谱元素字节）/ Q_INT64_C（3D 值域上界）/ quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h" // 族根 PcapDevice（Device<PcapHandle, PcapTask> + 虚工厂契约）
#include "Device/Pcap/hfnlDAQ/HfnlTask.h" // 本卡任务（形参结构体 HfnlTask::Config 由本官邸填发）
#include "Device/Pcap/hfnlDAQ/FrameProcessor.h" // 本卡帧处理器（形参结构体、创建与**所有权**都归本官邸——值成员）

// ============================================================
// HfnlConfig — 国实卡常量店（编译期常量；对齐 AppConfig 的官邸模式）
//
// 店立在子夹最高长官 HfnlDevice 的前面：读店的只有官邸——下面的类（HfnlTask / FrameWorker /
// FrameProcessor）各自声明形参结构体 Config，由 HfnlDevice 从店里填好结构体、连同 Task /
// Processor 实例一起创建分发，子类对店零认知（对齐"Dock 不读 AppConfig，AppWindow 填
// Dock::Config"）。UI 面板（DAQDock 型号页旋钮范围、RUNDock 采集时长）是店的直读者——
// 面板不是 Device 创建的子类，不走结构体分发，对齐 RUNDock 直取 kWorld 的既有惯例。
// 名字带型号前缀而非裸"DeviceConfig"：装配根（RUNManager）必然同 TU 包含多家设备头，
// 裸名 namespace 会静默合并撞名。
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

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官（B 方案继承延伸：一台 Device 一种 Task）
//
// 族根 PcapDevice 携带全部机制（锁骨架 / 状态机 / submitTask / 断联取消），本类补五件型号事：
//   ① makeAcqTask（族基虚工厂的国实实现）——上层持 PcapDevice& 调用；启动命令 p0/p1 在此
//      造好、作为 TaskBase 构造期数据随任务填发（命令词汇全体收口官邸），任务只剩判齐；
//   ② 参数分发官邸——常量店 HfnlConfig 只有本类读，下面各类的形参结构体在此填好，
//      随 Task / Processor 的创建一并发出；
//   ③ **值持有 FrameProcessor**（算 + 汇 + 六图 + 3D 上壳一体）——「由 Device 创建 Processer」
//      的彻底形态（原 HfnlDAQ 模块已裁撤）：图表与累积数据同设备共寿命，断线重连都在。
//      挂载归 AppWindow（经 processor() 出借 widget），投帧方（采集/测试协程）同口 submit；
//   ④ 参数下发口 sendParams——0xAA 参数词汇（原 HfnlTask::buildParams* 三件）与发送收口
//      本官邸：UI（DAQDock）只说意图与数值，成帧 + handle().send 直发、返 bool；
//   ⑤ 帧汇点 submitFrame（族基虚汇点的国实实现）——帧 + 出处元数据 → ProcessTask →
//      自家 processor_：投帧方（采集/测试协程）经族基到达，对处理器零认知。
// 加国耀 = 平行新增 LidarQDevice + 它自己的店与处理器（常发流无命令 + 帧重组判齐），
// 两实例可同连（BPF 过滤器护栏要求端口/设备 IP 至少一处不同）。
// ============================================================
class HfnlDevice final : public PcapDevice
{
    Q_OBJECT

public:
    // 处理器与设备同生（GUI 线程构造：本类是 RUNManager 值成员、随 AppWindow 起）——statusBar
    // 原样递给处理器：处理器是型号件，自己有资格持状态栏，不在此处类型消除成 std::function
    // （statusBar 是 AppWindow 首成员，寿命盖过本设备）；量程/维度随 processorConfig 一次装配。
    explicit HfnlDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : PcapDevice(statusBar, parent), processor_(processorConfig(), statusBar)
    {
    }

    // 任务创建：命令 + 形参现造现发（p0/p1 词汇 + 店 → HfnlTask）。虚派发点即本工厂——
    // 族基收参数、官邸出命令与任务；国耀官邸同参数给空命令表 + 帧重组判齐，协程一字不改。
    [[nodiscard]] std::shared_ptr<PcapTask> makeAcqTask(const int durationSec) const override
    {
        return std::make_shared<HfnlTask>(
            HfnlTask::Config{.allSpecByte = HfnlConfig::allSpecByte}, acqCommands(), durationSec);
    }

    // 帧汇点（族基虚汇点的国实实现）：帧 + 出处元数据 → 自家处理管线（ProcessTask →
    // processor_）。杀鸡取卵（takeFrame）在此完成；frameTime 取投帧时刻（与原协程侧行为一致）。
    void submitFrame(std::unique_ptr<const PcapResult> result, PcapAcqMeta meta) override
    {
        processor_.submit(std::make_shared<ProcessTask>(
            ResultBase::takeFrame(std::move(result)), meta.save, std::move(meta.sessionTime),
            std::move(meta.tag), QDateTime::currentDateTime(), std::move(meta.world), meta.phase));
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，族基 PcapDevice& 给不了——AppWindow 经
    // RUNManager::hfnl() 具体型号出借口取六图 widget 挂载。投帧已族基化（submitFrame），
    // 不再走此口。
    [[nodiscard]] FrameProcessor &processor() { return processor_; }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + handle().send
    // 直发（以太/IP/UDP 信封由会话的 PcapProtocol::wrap 在 pacSend 时上），任一帧失败即 false
    //（&& 短路）。词汇与 p0/p1 启动包同属这张卡的规范，随官邸走——族基给不了（国耀常发流
    // 无参数命令），调用方（DAQDock）经 hfnl() 到达；对仗 GMB 侧 SerialProtocol::build* + send。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return handle().send(buildParams(0x02, gain)) &&      // 0x02 = 增益
               handle().send(buildParams(0x03, maxValue)) &&  // 0x03 = 最大值
               handle().send(buildParams(0x04, durationSec)); // 0x04 = FFT 累积时长（秒）
    }

private:
    // ── 采集启动命令（p0/p1 双包；原 HfnlTask::buildCommand，随"命令退化为数据"收口官邸）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义未
    // 逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——UDP 信封由会话的
    // PcapProtocol::wrap 在 pacSend 时上。看门狗超时（onResendTimeout）原样重发本双包，
    // 对齐 V6 RestartReceive 的语义。
    [[nodiscard]] static QList<QByteArray> acqCommands()
    {
        static constexpr quint8 p0[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        static constexpr quint8 p1[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        return {QByteArray(reinterpret_cast<const char *>(p0), sizeof p0),
                QByteArray(reinterpret_cast<const char *>(p1), sizeof p1)};
    }

    // 0xAA 参数帧 payload 成帧（词汇内核）：AA + 命令字 + 大端 quint16 值。
    [[nodiscard]] static QByteArray buildParams(const quint8 cmd, const quint16 value)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(cmd));
        p.append(static_cast<char>(value >> 8 & 0xFF));
        p.append(static_cast<char>(value & 0xFF));
        return p;
    }

    // 处理器装配：六路数据汇的量程/维度 + worker 算法常量在此一次填好（店 →
    // FrameProcessor::Config，嵌套 FrameWorker::Config 由处理器再往下转交）。
    [[nodiscard]] static FrameProcessor::Config processorConfig()
    {
        return FrameProcessor::Config{
                .worker = {.homSpecElement = HfnlConfig::homSpecElement,
                           .homSpecElementIndex = HfnlConfig::homSpecElementIndex,
                           .cdlSpecElement = HfnlConfig::cdlSpecElement,
                           .cdlSpecElementIndex = HfnlConfig::cdlSpecElementIndex,
                           .homSpecDbin = HfnlConfig::homSpecDbin,
                           .homSpecFreq = HfnlConfig::homSpecFreq,
                           .homFreq2WsSlope = HfnlConfig::homFreq2WsSlope,
                           .homFreq2WsIntercept = HfnlConfig::homFreq2WsIntercept,
                           .homDBinDist = HfnlConfig::homDBinDist,
                           .cdlSpecDbin = HfnlConfig::cdlSpecDbin,
                           .cdlSpecFreq = HfnlConfig::cdlSpecFreq,
                           .cdlFreq2WsSlope = HfnlConfig::cdlFreq2WsSlope,
                           .cdlFreq2WsIntercept = HfnlConfig::cdlFreq2WsIntercept,
                           .cdlDBinDist = HfnlConfig::cdlDBinDist},
                .plt3dValMin = HfnlConfig::plt3dValMin,
                .plt3dValMax = HfnlConfig::plt3dValMax,
                .plt2dDistMin = HfnlConfig::plt2dDistMin,
                .plt2dHomDistMax = HfnlConfig::plt2dHomDistMax,
                .plt2dCdlDistMax = HfnlConfig::plt2dCdlDistMax,
                .plt2dWsMin = HfnlConfig::plt2dWsMin,
                .plt2dWsMax = HfnlConfig::plt2dWsMax,
                .plt2dCnrMin = HfnlConfig::plt2dCnrMin,
                .plt2dCnrMax = HfnlConfig::plt2dCnrMax,
                .barbMaxColumns = HfnlConfig::barbMaxColumns};
    }

    FrameProcessor processor_; // 值成员（声明即所有权）：析构先 quit+wait 停 worker 再亡图
};
