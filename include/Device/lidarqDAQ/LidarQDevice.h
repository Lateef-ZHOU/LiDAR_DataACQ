#pragma once
#include <memory>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/DAQDevice.h"             // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/lidarqDAQ/LidarQProcessor.h" // 本卡处理器（值成员，含三路数据汇）
#include "Device/lidarqDAQ/LidarQRunSide.h"   // 运行侧：帧头布局 + 规格预设 + 收集器 + 规格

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
//   ① 斗出口 makeCollector：收一次 run 的全部参数（本卡形状 geo 是官邸出生属性，不经调用面）；
//   ② 参数配置直发口 sendParams：0xAA 词，独立配置，不进 run 的启动流程——协程体在进入采集
//      循环前调一次即可，不必每次收一帧就重发（该硬件无"开始"这个动作可挂靠，累积时间也不是
//      "每帧"的参数）。**收裸命令字而非一串具名口**，理由见该函数注。
// ============================================================
class LidarQDevice final : public DAQDevice<PcapHandle, LidarQCollector>
{
    Q_OBJECT

public:
    LidarQDevice(const LidarQGeometry &geo, const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DAQDevice(statusBar, parent), geo_(geo), processor_(geo, statusBar)
    {
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，模板层给不了。投帧走本官邸的 onCollected，
    // 不经此口——此口只为上层取 widget 挂载。
    [[nodiscard]] LidarQProcessor &processor() { return processor_; }

    // 斗出口：**一次 run 的全部参数**就地成一只斗；本卡形状 geo 是官邸自带的出生属性，不经
    // 调用面。拼写 `co_await RunAwaiter{daq, daq.order(daq.makeCollector(save, …))}`，
    // 或直接走族口 daq.acquire(save, sessionTime, tag)。
    // 参数序见 LidarQCollector 的 ctor 注。
    [[nodiscard]] LidarQCollector makeCollector(const bool save, QDateTime sessionTime,
                                                QString tag) const
    {
        return LidarQCollector{geo_, save, std::move(sessionTime), std::move(tag)};
    }

    // ── 参数配置直发口（唯一一个；不进 buildStart，见类注）─────────────────────────
    // 用法：`daq.sendParams(LidarQConfig::CmdAccumulationTime, seconds);`
    //
    // **本口收裸命令字，而不是按参数名开一串具名口**——因为本卡的命令字表只证实了一个
    // （0x01 累积时间，见 LidarQConfig::CmdAccumulationTime）。参考工程全工程只发那一个包，
    // 增益 / 最大值之类在它那儿根本不存在；若照国实卡的表填 0x02 / 0x03，那是**猜**，而且
    // 是从一张已经对不上的表上猜——国实卡的累积时长是 0x04，本卡是 0x01，唯一能对照的那项
    // 就已经不一致。
    // 官邸在此提供的是**已证实的报文格式**（0xAA + 命令字 + 大端 quint16），不是编造的命令字
    // 语义。真码接机核出来后，往 LidarQConfig 里加具名常量即可，本口无需改动。
    bool sendParams(const quint8 cmd, const quint16 value) const
    {
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return send({QByteArray(p, sizeof p)});
    }

private:
    // 采集卡族口（NVI 可变点）：照族级三样造一只斗。本卡的形状 geo 是官邸的出生属性，
    // 不经调用面；积分时长走 sendParams 直发口，不属于本次 run。故族级三样恰好够用。
    [[nodiscard]] LidarQCollector makeAcqCollector(const bool save, const QDateTime &sessionTime,
                                                   const QString &tag) const override
    {
        return makeCollector(save, sessionTime, tag);
    }

    // [主] 交付当场：**份额原样转交处理器，不拆包**（判空与取材归消费端——代客解引用禁令）。
    // 参数与产物如今同住一只斗，递一份即两样都到。
    void onCollected(const std::shared_ptr<const LidarQCollector> &collector) override
    {
        processor_.submit(collector);
    }

    const LidarQGeometry geo_; // 本卡规格：出生即定，终身不变
    LidarQProcessor processor_; // 帧处理器（值成员，与设备同生；geo_ 声明在前 → 构造时已可用）
};
