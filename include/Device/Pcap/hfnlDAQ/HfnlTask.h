#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include "Device/Pcap/PcapTask.h" // 族基 PcapTask / PcapResult（一台 Device 一种 Task 的收口点）

// ============================================================
// HfnlTask.h — 国实卡任务（随采集卡走的判齐规范）
//
// 命令词汇全体收口官邸 HfnlDevice：p0/p1 启动双包在 makeAcqTask 造好、作为 TaskBase 构造期
// 数据随任务填发（原 buildCommand 虚契约已退化），0xAA 参数词汇在直发口 sendParams。
// 本类只剩「怎么算收齐一帧」——makeResult 把判齐阈值烤进 HfnlResult，是族基 PcapTask 之下
// 最薄的型号切面。换卡 = 平行新增 LidarQTask（空命令表 + 帧重组判齐，族基收口全不动）。
// 底层协议（IP/UDP/ARP）是传输，与卡无关，住 Device/Pcap/PcapProtocol.h。
// ============================================================

// ============================================================
// HfnlResult — 国实卡原始帧（worker 填、主线程接管）：裸累积，判齐 = 攒够 allSpecByte
// （阈值经 HfnlTask::makeResult 分发注入——不再回读常量类，原先"类体在前、函数体在后"
//   的定义序束缚随之消失，两个覆写就地内联。）
// ============================================================
class HfnlResult final : public PcapResult
{
public:
    explicit HfnlResult(const int allSpecByte) : allSpecByte_(allSpecByte) { reserve(allSpecByte_); }

private:
    void doFeed(const QByteArray &data) override { append(data); }

    [[nodiscard]] bool checkComplete() const override { return size() >= allSpecByte_; }

    const int allSpecByte_; // 判齐阈值 = 整帧字节数（HOM+CDL 两谱；亦是构造期预留量）
};
Q_DECLARE_METATYPE(HfnlResult *)

// ============================================================
// HfnlTask — 国实卡任务（命令与形参全由官邸填发；本类只剩判齐工厂）
// ============================================================
class HfnlTask final : public PcapTask
{
public:
    // 形参结构体：本类（含它工厂出的 HfnlResult）需要的全部型号常量。
    // 官邸 HfnlDevice 从常量店 HfnlConfig 填好传入——分发靠结构体，不靠回读。
    struct Config
    {
        int allSpecByte; // 判齐阈值（= HfnlResult 预留量）
    };

    // 命令（p0/p1 启动双包）由官邸随工厂造好传入（见 HfnlDevice::makeAcqTask / acqCommands）。
    HfnlTask(const Config &cfg, QList<QByteArray> commands, const int sec)
        : PcapTask(std::move(commands), sec), cfg_(cfg) {}

    // 族基虚工厂的国实实现：裸累积结果（判齐阈值随 Config 分发）。
    [[nodiscard]] std::unique_ptr<PcapResult> makeResult() const override
    {
        return std::make_unique<HfnlResult>(cfg_.allSpecByte);
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override 设备层 buildStopCommand（用基类默认空）。
    // TODO: 硬件支持后在 PcapDevice::buildStopCommand override——解决"上次采集尾巴混进下次"的重入。

private:
    const Config cfg_; // 官邸分发来的型号常量（值持有：Task 是移交 Device 的值类型，不牵店的寿命）
};
