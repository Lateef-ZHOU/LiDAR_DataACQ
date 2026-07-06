#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include "Device/Pcap/PcapTask.h" // 族基 PcapTask / PcapResult（一台 Device 一种 Task 的收口点）
#include "Device/Pcap/hfnlDAQ/HfnlConfig.h" // 型号夹宪法（判齐阈值 allSpecByte 直读——夹内居民不经摆渡）

// ============================================================
// HfnlTask.h — 国实卡任务（随采集卡走的判齐规范）
//
// 命令词汇全体收口官邸 HfnlDevice：p0/p1 启动双包在 makeAcqTask 造好、作为 TaskBase 构造期
// 数据随任务填发（原 buildCommand 虚契约已退化），0xAA 参数词汇在直发口 sendParams。
// 本类只剩「怎么算收齐一帧」——判齐阈值直读宪法 HfnlConfig（2026-07-06 修正案：形参结构体
// 只立在通用边界，原 Config{allSpecByte} 摆渡随之消亡），是族基 PcapTask 之下最薄的型号切面。
// 换卡 = 平行新增 LidarQTask（空命令表 + 帧重组判齐，族基收口全不动）。
// 底层协议（IP/UDP/ARP）是传输，与卡无关，住 Device/Pcap/PcapProtocol.h。
// ============================================================

// ============================================================
// HfnlResult — 国实卡原始帧（worker 填、主线程接管）：裸累积，判齐 = 攒够 HfnlConfig::allSpecByte
// （宪法是 namespace 常量而非类成员——直读无定义序束缚，两个覆写就地内联。）
// ============================================================
class HfnlResult final : public PcapResult
{
public:
    HfnlResult() { reserve(HfnlConfig::allSpecByte); }

private:
    void doFeed(const QByteArray &data) override { append(data); }

    [[nodiscard]] bool checkComplete() const override { return size() >= HfnlConfig::allSpecByte; }
};
Q_DECLARE_METATYPE(HfnlResult *)

// ============================================================
// HfnlTask — 国实卡任务（命令由官邸填发；本类只剩判齐工厂）
// ============================================================
class HfnlTask final : public PcapTask
{
public:
    // 命令（p0/p1 启动双包）由官邸随工厂造好传入（见 HfnlDevice::makeAcqTask / acqCommands）。
    HfnlTask(QList<QByteArray> commands, const int sec) : PcapTask(std::move(commands), sec) {}

    // 族基虚工厂的国实实现：裸累积结果（判齐阈值 HfnlResult 自读宪法）。
    [[nodiscard]] std::unique_ptr<PcapResult> makeResult() const override
    {
        return std::make_unique<HfnlResult>();
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override 设备层 buildStopCommand（用基类默认空）。
    // TODO: 硬件支持后在 PcapDevice::buildStopCommand override——解决"上次采集尾巴混进下次"的重入。
};
