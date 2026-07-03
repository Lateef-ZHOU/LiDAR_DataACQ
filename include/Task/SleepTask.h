#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include "Task/TaskBase.h"
#include "Task/SleepWire.h" // 命令线格式（本 Task 持有；SleepHandle 解码共用）

// ============================================================
// SleepResult / SleepTask — 伪设备"睡眠"的结果 / 任务（标准 Task 类）
//
// 跟 GMB/DAQ 完全同构地住在 Task 层。命令字节由 Task/SleepWire 编解
// （与 SleepHandle 共用），故 buildCommand 编进等待毫秒数，SleepHandle::doSend
// 解出来起 QTimer。SleepResult 收到 timer 喂的 1 字节即完成。
// ============================================================
class SleepResult : public ResultBase
{
public:
    // worker 到点回传的就是实际睡眠时长（QTimer::interval），解出来物尽其用。
    [[nodiscard]] qint32 sleptMs() const
    {
        return SleepWire::decodeMs(static_cast<const QByteArray &>(*this));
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

    // 命令即"等多少毫秒"——SleepHandle 据此起 QTimer。
    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        return {SleepWire::encodeMs(durationMs_)};
    }

    // resend 超时须比实际等待长几秒：保证 timer 到点（sleep 结束）先于
    // DeviceBase 的 onResendTimeout 触发，否则 resend 重发命令把表重置，
    // 永远等不完。
    [[nodiscard]] int expectedDurationMs() const override { return durationMs_ + kResendMarginMs; }

    [[nodiscard]] std::unique_ptr<SleepResult> makeResult() const
    {
        return std::make_unique<SleepResult>();
    }

    // 中止指令：撤表（finishRun(nullptr) 会发它，把 worker 的 QTimer 停掉）。
    [[nodiscard]] static QList<QByteArray> buildStopCommand()
    {
        return {SleepWire::encodeMs(SleepWire::kDisarm)};
    }

private:
    static constexpr int kResendMarginMs = 3000;  // expected = 等待时长 + 这个余量
    int durationMs_;
};
