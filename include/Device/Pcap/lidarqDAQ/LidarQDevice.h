#pragma once
#include <memory>
#include <QByteArray>
#include "Device/Pcap/PcapDevice.h"               // 族级连接机制 PcapHandle
#include "Device/Pcap/lidarqDAQ/LidarQProcessor.h" // 本卡处理器（值成员，含三路数据汇）
#include "Device/Pcap/lidarqDAQ/LidarQRunSide.h"   // 运行侧：帧头布局 + 规格预设 + 收集器 + 规格

// ============================================================
// LidarQDevice.h — 国耀采集卡型号夹的**官邸**（运行侧的收集器与规格住 LidarQRunSide.h，
// 分家理由同 hfnlDAQ：重依赖只挂官邸一侧，运行侧那一簇不背它）。
//
// 处理器 LidarQProcessor 已落地（2026-09-04）：管线与国实卡同形（谱 → 3D / 径向风 → 2D /
// 风廓线 → 风羽图 + 三类落盘），**但两个物理常量是占位**（LidarQConfig::Freq2WsSlope /
// DBinDist = 1，待实测回填）——参考工程给不了值：其 VTKWSCNR2DPlot.h/.cpp 是**空壳**
// （14/27 字节，只有一行 include），压根不算风速，两份 GlobalParams.h 里一个物理常量都没有。
// 占位期风速数值无物理意义，**但管线是真的**：真常量一到只改常量店一处。
// ============================================================

// ============================================================
// LidarQDevice — 国耀采集卡设备子类：子夹最高长官。规格构造期一次性传入本卡规格
// （LidarQGeometry），终身不变——两张卡是两个 LidarQDevice 实例，靠构造期传入的预设区分
// （LidarQGeometry::Geo450x200 / Geo640x128），不是两个类型。补两件型号事：
//   ① 规格出口 makeSpec：无 per-run 参数（见文件头注——处理管线未定，暂无元信息可传）；
//   ② 累积时间直发口 sendAccumulationTime：0xAA 0x01 词，独立配置，不进 run 的启动流程
//      ——协程体在进入采集循环前调一次即可，不必每次收一帧就重发（该硬件无"开始"这个
//      动作可挂靠，累积时间也不是"每帧"的参数）。
// ============================================================
class LidarQDevice final : public Device<PcapHandle, LidarQSpec>
{
    Q_OBJECT

public:
    LidarQDevice(const LidarQGeometry &geo, const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent), geo_(geo), processor_(geo, statusBar)
    {
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，模板层给不了。投帧走本官邸的 onCollected，
    // 不经此口——此口只为上层取 widget 挂载。
    [[nodiscard]] LidarQProcessor &processor() { return processor_; }

    // 规格出口：UI/编排层只给族级采集上下文 meta（这一帧从哪来），本卡规格 geo 是官邸自带的
    // 出生属性，不经调用面。调用面拼写 `RunItem run{daq, daq.makeSpec(meta)};`。
    [[nodiscard]] LidarQSpec makeSpec(AcqMeta meta) const { return LidarQSpec(geo_, std::move(meta)); }

    // ── 参数直发口（0xAA 词汇；三件各自独立配置，都不进 buildStart，见类注）───────────
    // 累积时间：协程体在采集循环前调一次即可（该硬件无"开始"动作可挂靠，也不是每帧的参数）。
    bool sendAccumulationTime(const quint16 seconds) const { return send({buildParams(0x01, seconds)}); }
    // 增益 / 最大值：**命令字未经证实**，见 buildParams 注——接机第一件事是核这两个码。
    bool sendGain(const quint16 gain) const { return send({buildParams(0x02, gain)}); }
    bool sendMaxValue(const quint16 maxValue) const { return send({buildParams(0x03, maxValue)}); }

private:
    // [worker 线程] 判齐当场：**份额原样转交处理器，不拆包**（帧与 meta 本就都在斗里，拆了
    // 再拼是白过一道手——代客解引用禁令，取材归消费端）。submit 是队列连接，本线程不阻塞。
    void onCollected(const std::shared_ptr<const LidarQCollector> &collector) override
    {
        processor_.submit(collector);
    }

    // 0xAA 参数帧 payload 成帧（词汇内核，同 Hfnl 的 buildParams 形制）：AA + 命令字 +
    // 大端 quint16 值。
    //
    // **命令字只有 0x01 是证实过的**（参考工程 DAQManager::SendDAQParamsConfig 的字节格式，
    // 且那是**全工程唯一的下行报文**——增益 / 最大值在参考实现里根本不存在，两份部署工程
    // 逐字节相同地都只发这一个包）。0x02 增益 / 0x03 最大值是**借国实卡那张表**填的
    // （HfnlDevice::sendParams），而两张表在唯一能对照的那一项上**已经不一致**：国实卡的
    // 累积时长是 0x04，本卡是 0x01。故这两个码是待证实的假设，不是抄来的事实。
    // TODO[接机]: 用真机核这两个码。核实前别把这两个口接上 UI 旋钮——发错命令字未必是
    //             "无反应"那么客气，可能落到别的寄存器上。
    [[nodiscard]] static QByteArray buildParams(const quint8 cmd, const quint16 value)
    {
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return {p, sizeof p};
    }

    const LidarQGeometry geo_; // 本卡规格：出生即定，终身不变
    LidarQProcessor processor_; // 帧处理器（值成员，与设备同生；geo_ 声明在前 → 构造时已可用）
};
