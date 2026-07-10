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
// 三私有虚的 std 实现（Device<H,C,M> 拉模式消费口——机制层持 meta=毫秒数"随时找子类要"，
// 无衍生物快照）：命令从词典 encodeMs 现场成词（SleepSession 据此起截止表）、看门狗 =
// 等待时长 + 店里的余量、收集器收到点帧即完成。
// ============================================================
class StdSleepDevice final : public SleepDevice
{
    Q_OBJECT

public:
    using SleepDevice::SleepDevice;

private:
    [[nodiscard]] QList<QByteArray> buildCommands(const int &durationMs) const override
    {
        return {SleepProtocol::encodeMs(durationMs)};
    }

    [[nodiscard]] int expectedDurationMs(const int &durationMs) const override
    {
        return durationMs + StdSleepConfig::resendMarginMs;
    }

    [[nodiscard]] std::unique_ptr<SleepCollector> makeCollector(const int &) const override
    {
        return std::make_unique<SleepCollector>();
    }
};
