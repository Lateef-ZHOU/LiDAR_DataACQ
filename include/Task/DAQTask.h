#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include "Task/DAQFrame.h" // DAQ 帧数据定义（谱格式 + 包字节），本 Task 层持有
#include "Task/TaskBase.h"

// ============================================================
// DAQResult — 数采原始帧（worker 填、主线程接管）
// ============================================================
class DAQResult : public ResultBase
{
public:
    DAQResult()
    {
        reserve(DAQFrame::allSpecByte);
    }

    // 只读视图：用于 peek（大小、空判等），不夺所有权
    [[nodiscard]] const QByteArray &rawFrame() const { return *this; }

private:
    void doFeed(const QByteArray &data) override { append(data); }

    [[nodiscard]] bool checkComplete() const override
    {
        return size() >= DAQFrame::allSpecByte;
    }
};
Q_DECLARE_METATYPE(DAQResult *)

// ============================================================
// DAQTask — 数采任务模板
// ============================================================
class DAQTask : public TaskBase<DAQResult>
{
public:
    using ResultType = DAQResult;

    int durationSec = 1;

    DAQTask() = default;
    explicit DAQTask(const int sec) : durationSec(sec) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        // TODO: DAQ 采集启动包（p0/p1 双包协议）
        return {};
    }

    [[nodiscard]] int expectedDurationMs() const override { return (durationSec + 2) * 1000; }

    [[nodiscard]] std::unique_ptr<DAQResult> makeResult() const
    {
        return std::make_unique<DAQResult>();
    }
    // 中止命令：数采硬件暂无 abort 字节协议，故不 override 设备层 buildStopCommand（用基类默认空）。
    // TODO: 硬件支持后在 PcapDevice::buildStopCommand override——解决"上次采集尾巴混进下次"的重入。
};
