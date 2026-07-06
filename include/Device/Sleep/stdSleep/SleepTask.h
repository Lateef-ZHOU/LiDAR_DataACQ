#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include "Device/TaskBase.h"
#include "Device/Sleep/stdSleep/SleepProtocol.h" // 睡眠协议词典（同夹型号件；取词下发——对仗 SerialTask 调 SerialProtocol::build*）

// ============================================================
// SleepResult / SleepTask — 伪设备"睡眠"的结果 / 任务（标准 Task 类）
//
// 跟 GMB/DAQ 完全同构地住在 Task 层。命令字节从 SleepProtocol 词典取（词典随设备族住
// Device/Sleep/，对仗 SerialTask 调 SerialProtocol::build*）：buildCommand 编进等待毫秒数，
// SleepSession::doSend 解出来起截止表（cv 等待）。SleepResult 收到到点喂的一帧即完成。
// ============================================================
class SleepResult : public ResultBase
{
public:
    // worker 到点回传的就是实际睡眠时长（会话记下的表长），解出来物尽其用。
    [[nodiscard]] qint32 sleptMs() const
    {
        return SleepProtocol::decodeMs(static_cast<const QByteArray &>(*this));
    }

private:
    void doFeed(const QByteArray &data) override { append(data); }
    [[nodiscard]] bool checkComplete() const override
    {
        return size() >= static_cast<qsizetype>(sizeof(qint32));  // 收齐一个时长即完成
    }
};

class SleepTask : public TaskBase<SleepResult>
{
public:
    using ResultType = SleepResult;

    explicit SleepTask(int durationMs) : durationMs_(durationMs) {}

    // 命令即"等多少毫秒"——SleepSession 据此起截止表。
    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        return {SleepProtocol::encodeMs(durationMs_)};
    }

    // resend 超时须比实际等待长几秒：保证截止表到点（sleep 结束）先于
    // DeviceBase 的 onResendTimeout 触发，否则 resend 重发命令把表重置，
    // 永远等不完。
    [[nodiscard]] int expectedDurationMs() const override { return durationMs_ + kResendMarginMs; }

    [[nodiscard]] std::unique_ptr<SleepResult> makeResult() const
    {
        return std::make_unique<SleepResult>();
    }
    // 中止命令（撤表）已上移到设备层 SleepDevice::buildStopCommand——Task 只管 buildCommand（运行）。

private:
    static constexpr int kResendMarginMs = 3000;  // expected = 等待时长 + 这个余量
    int durationMs_;
};
