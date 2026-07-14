#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include "Device/Sleep/SleepDevice.h" // 族根 SleepDevice（设备栈；构造即自连，同文件含 Session / Handle）
#include "Device/Sleep/stdSleep/SleepProtocol.h" // 词典（encodeMs——命令在工厂期就地造好随任务填发）
#include "Device/Sleep/stdSleep/StdSleepConfig.h" // 型号夹宪法（看门狗余量直读）

// （常量店已独立成 StdSleepConfig.h——型号夹宪法，三族形制统一。）

// ============================================================
// StdSleepDevice — 睡眠伪设备子类：子夹最高长官（对仗 SqafDevice / HfnlDevice）
//
// 主动知识公开口的 std 实现（响应器统一：Hook 已死——唯一消费者 RunAwaiter 构造期从
// meta=毫秒数现场衍生）：命令从词典 encodeMs 现场成词（SleepSession 据此起截止表）、
// 看门狗 = 等待时长 + 店里的余量（awaiter 自持）；+ 唯一私有虚 makeCollector（收到点帧
// 即完成）。
// ============================================================
class StdSleepDevice final : public SleepDevice
{
    Q_OBJECT

public:
    using SleepDevice::SleepDevice;

    [[nodiscard]] QList<QByteArray> buildCommands(const int &durationMs) const override
    {
        return {SleepProtocol::encodeMs(durationMs)};
    }

    [[nodiscard]] int expectedDurationMs(const int &durationMs) const override
    {
        return durationMs + StdSleepConfig::resendMarginMs;
    }

private:
    [[nodiscard]] std::unique_ptr<SleepCollector> makeCollector(const int &) const override
    {
        return std::make_unique<SleepCollector>();
    }
};
