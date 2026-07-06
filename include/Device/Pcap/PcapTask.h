#pragma once
#include <memory>
#include <QByteArray>
#include "Device/TaskBase.h"

// ============================================================
// PcapTask / PcapResult — 数采**族基类**（Task/Result 契约的 Pcap 切面，机制层）
//
// B 方案（继承延伸）的收口点：一台 Device 一种 Task——每张卡一个设备子类
// （HfnlDevice / LidarQDevice…），各自的任务/结果派生本对基类。`Device<PcapHandle, PcapTask>`
// 只实例化**一次**，全部卡共用（cachedTask_ / submitTask / Awaiter 都收族基类型）；
// RUNManager 经 PcapDevice::makeAcqTask 虚工厂拿任务，对具体型号零认知。
//
// 族基只放**跨卡共有**的采集语义：durationSec（采集时长）+ 完成看门狗 expectedDurationMs。
// 命令（国实 p0/p1 双包 vs 国耀常发流无命令）与判齐（裸累积判字节 vs 帧重组）随型号虚化：
// buildCommand 沿用 TaskBase 纯虚，makeResult 在此声明纯虚（ResultType 族内统一为 PcapResult）。
// ============================================================

// PcapResult — 族基：暂无跨卡共同实现，占型号维度（HfnlResult 裸累积 / LidarQResult 帧重组
// 各自 doFeed/checkComplete）。字节的取走口是 ResultBase::takeFrame（族无关）。
class PcapResult : public ResultBase
{
public:
    // 只读视图：用于 peek（大小、空判等），不夺所有权。
    [[nodiscard]] const QByteArray &rawFrame() const { return *this; }
};

class PcapTask : public TaskBase<PcapResult>
{
public:
    using ResultType = PcapResult;

    explicit PcapTask(const int sec) : durationSec(sec) {}

    // 完成看门狗：须比实际采集时长宽几秒（对齐 resend 语义——超时即重发命令/重置等待）。
    [[nodiscard]] int expectedDurationMs() const override { return (durationSec + 2) * 1000; }

    // 型号虚化：结果容器的判齐方式随卡走（返回族基指针；worker 经 const 视图调用）。
    [[nodiscard]] virtual std::unique_ptr<PcapResult> makeResult() const = 0;

    int durationSec = 1; // 跨卡共有：采集时长（秒）
};
