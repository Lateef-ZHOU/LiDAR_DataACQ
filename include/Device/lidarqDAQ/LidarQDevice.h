#pragma once
#include <optional>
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
class LidarQDevice final : public DAQDevice<PcapHandle, LidarQCollector, LidarQProcessor>
{
    Q_OBJECT

public:
    // 本卡的形状 geo 是处理器的前置参数（图表按行列建），故递给族层由它就地直构；出借口
    // processor() 也在族层，返具体型。
    LidarQDevice(const LidarQGeometry &geo, const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DAQDevice(statusBar, parent, geo), geo_(geo)
    {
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
    // 采集卡族口之一（NVI 可变点）。造斗本身零参（形状 geo 是官邸出生属性），但本口还要
    // 落实族口带下来的**累积时间**——本卡把它当**卡上的常设值**（`sendParams` 一条命令），
    // 不进斗、不属于任何一次 run，故不能像国实卡那样交给收集器。
    // **只在变化时发**：族口每采一帧就调一次，而这是个常设值；不设这道闸就会按帧率往卡上重发
    // 同一个值。`sentAccum_` 记的是"已经告诉过卡的那个数"，与卡上的实际值一一对应。
    // （原先还有一个公开的零参 `makeCollector()`，与本口逐字相同且**零外部调用者**，
    //  2026-09-11 折叠进来。）
    [[nodiscard]] std::shared_ptr<LidarQCollector> makeAcqCollector(std::optional<int> accumSec) override
    {
        if (accumSec && accumSec != sentAccum_)
        {
            sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(*accumSec));
            sentAccum_ = accumSec;
        }
        return std::make_shared<LidarQCollector>(geo_);
    }



    const LidarQGeometry geo_; // 本卡规格：出生即定，终身不变
    // [主] 已经告诉过卡的那个累积时间；空 = 从没设过。**它是卡上那个值的镜像**，不是本次 run
    // 的参数——故住官邸而不进斗（与国实卡恰好相反，两卡对同一个概念的落地形式本就不同）。
    std::optional<int> sentAccum_;

};
