#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include "Device/TaskBase.h"
#include "Device/Sleep/stdSleep/SleepProtocol.h" // 睡眠协议词典（同夹型号件；此处只用 decodeMs 解回传——encodeMs 取词已随命令填发上移官邸）

// ============================================================
// SleepResult / SleepTask — 伪设备"睡眠"的结果 / 任务（标准 Task 类）
//
// 跟 GMB/DAQ 完全同构地住在 Task 层。命令（编码等待毫秒数的一帧，SleepSession::doSend 解出
// 来起截止表）已退化为 TaskBase 构造期数据——官邸 StdSleepDevice::makeSleepTask 从词典造好
// 连同看门狗时长填发。SleepResult 收到到点喂的一帧即完成。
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

    // 命令（编码等待毫秒的一帧）与看门狗时长由官邸工厂填发——本类只剩「收帧即完成」的
    // 结果工厂（原 Config{resendMarginMs} / durationMs_ 随命令退化消亡，余量语义在官邸）。
    SleepTask(QList<QByteArray> commands, const int expectedDurationMs)
        : TaskBase(std::move(commands), expectedDurationMs) {}

    [[nodiscard]] std::unique_ptr<SleepResult> makeResult() const
    {
        return std::make_unique<SleepResult>();
    }
    // 中止命令（撤表）已上移到设备层 SleepDevice::buildStopCommand——Task 只携带运行命令（数据）。
};
