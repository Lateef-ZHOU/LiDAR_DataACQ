#pragma once
#include <memory>
#include <QByteArray>
#include "Device/Pcap/AcqSaver.h"                // 族级落盘：原始帧（本卡现阶段的唯一消费者）
#include "Device/Pcap/PcapDevice.h"              // 族级连接机制 PcapHandle
#include "Device/Pcap/lidarqDAQ/LidarQRunSide.h" // 运行侧：帧头布局 + 规格预设 + 收集器 + 规格

// ============================================================
// LidarQDevice.h — 国耀采集卡型号夹的**官邸**（运行侧的收集器与规格住 LidarQRunSide.h，
// 分家理由同 hfnlDAQ：重依赖只挂官邸一侧，运行侧那一簇不背它）。
//
// **本卡现阶段还没有处理器**（对仗 hfnlDAQ 的 HfnlProcessor）：谱怎么算风速、CNR 与风廓线
// 尚未定形，而参考工程给不了范本——其 VTKWSCNR2DPlot.h/.cpp 是**空壳**（14/27 字节，只有
// 一行 include），全工程实际只做 3D 谱面 + 原始帧落盘；GlobalParams.h 里一个物理常量都没有
// （采样率 / 波长 / 门距 / 频率→风速的斜率截距全缺）。算法层遂留白，等实测常量。
//
// **但落盘不必等**：原始帧落盘一个型号字节都不碰，族级 AcqSaver::saveRawFrame 现成——这已是
// 参考工程 DAQManager::SaveData() 的全部持久化行为。故 onCollected 就地落盘；处理器落地后
// 此处改投 processor_，落盘随之迁进 worker（同国实卡形制）。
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

    // 规格出口：UI/编排层只给族级采集上下文 meta（这一帧从哪来），本卡规格 geo 是官邸自带的
    // 出生属性，不经调用面。调用面拼写 `RunItem run{daq, daq.makeSpec(meta)};`。
    [[nodiscard]] LidarQSpec makeSpec(AcqMeta meta) const { return LidarQSpec(geo_, std::move(meta)); }

    // 累积时间配置：协程体在采集循环前调一次（不进 buildStart，见类注）。
    bool sendAccumulationTime(const quint16 seconds) const { return send({buildAccumulationTime(seconds)}); }

private:
    // [worker 线程] 判齐当场：本卡暂无处理器，就地按 meta.save 落原始帧（saveRawFrame 自判
    // 开关、拷一份 COW 份额起 detached 线程即返回，不在采集线程上做 IO）。**份额原样收下、
    // 就地自解**——取材归消费端。处理器落地后此处改成 processor_.submit(collector)。
    void onCollected(const std::shared_ptr<const LidarQCollector> &collector) override
    {
        if (!collector)
            return;
        AcqSaver::saveRawFrame(collector->frame(), collector->meta());
    }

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
