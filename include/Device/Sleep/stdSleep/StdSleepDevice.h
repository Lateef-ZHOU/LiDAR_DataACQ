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
// 主动知识公开口的 std 实现（**消费现状**：只有 expectedDurationMs 仍被 Device::start 衍生
// 上表；**buildCommands 暂无消费者**——基类已不硬编码 onStart/onStop [用户]，待本官邸自连
// runChanged 自行发 [TODO，见 DeviceBase 的 runChanged 注]；在此之前起不了截止表）：
// 命令从词典 encodeMs 现场成词（SleepHandle 据此起截止表）、
// 看门狗 = 等待时长 + 店里的余量（Device 看门狗上表）；+ RX 政策 onRX（到点帧即成品
// ——收集器家族已随删减令处决，判齐一行归官邸）。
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
    // [worker] RX 政策口：到点帧即成品（帧内容 = 实际睡眠时长的 encodeMs 编码——原样交付，
    // 消费者按需 decodeMs；无累积无判据，伪设备的判齐 = 收到即齐）。
    [[nodiscard]] RXRuling onRX(const QByteArray &raw, const std::shared_ptr<const int> &) override
    {
        return {RXRuling::Decode, false, raw};
    }
};
