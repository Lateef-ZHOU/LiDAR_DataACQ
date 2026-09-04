#pragma once
#include <QByteArray>
#include "Device/Pcap/PcapDevice.h"          // 族级连接机制 PcapHandle
#include "Device/Pcap/lidarqDAQ/LidarQRunSide.h" // 运行侧：帧头布局 + 规格预设 + 收集器 + 规格

// ============================================================
// LidarQDevice.h — 国耀采集卡型号夹的**官邸**（运行侧的收集器与规格住 LidarQConfig.h，
// 分家理由同 hfnlDAQ：重依赖只挂官邸一侧，运行侧那一簇不背它）。本卡现阶段还没有处理器
// （对仗 hfnlDAQ 的 HfnlProcessor）——帧收齐后交给谁消费尚未设计，故 onCollected 未覆写、
// makeSpec 也无 per-run 元信息（tag/save/world/phase 之类，对仗国实卡的 HfnlAcqMeta）可传。
// 处理管线定下来之前不预先猜一套元信息形状。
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
        : Device(statusBar, parent), geo_(geo)
    {
    }

    // 规格出口：调用面拼写 `RunItem run{daq, daq.makeSpec()};`。
    [[nodiscard]] LidarQSpec makeSpec() const { return LidarQSpec(geo_); }

    // 累积时间配置：协程体在采集循环前调一次（不进 buildStart，见类注）。
    bool sendAccumulationTime(const quint16 seconds) const { return send({buildAccumulationTime(seconds)}); }

private:
    // 0xAA 参数帧 payload 成帧（词汇内核，同 Hfnl 的 buildParams 形制）：AA + 命令字 +
    // 大端 quint16 值。0x01 = 累积时间（秒）——旧参考实现 SendDAQParamsConfig 的字节格式。
    [[nodiscard]] static QByteArray buildAccumulationTime(const quint16 seconds)
    {
        const char p[] = {'\xAA', '\x01', static_cast<char>(seconds >> 8 & 0xFF),
                          static_cast<char>(seconds & 0xFF)};
        return {p, sizeof p};
    }

    const LidarQGeometry geo_; // 本卡规格：出生即定，终身不变
};
