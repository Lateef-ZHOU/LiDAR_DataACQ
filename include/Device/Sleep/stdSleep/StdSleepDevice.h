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
// 主动知识公开口的 std 实现（消费者 = Device 的 onPreStart 发命令 + 起表 / onPostStop 停表 +
// 发撤表命令）：命令从词典 encodeMs 现场成词（SleepHandle 据此起截止表）、
// 看门狗 = 等待时长 + 店里的余量（Device 看门狗上表）；+ RX 政策 onRX（到点帧即成品
// ——收集器家族已随删减令处决，判齐一行归官邸）。
// ============================================================
class StdSleepDevice final : public SleepDevice
{
    Q_OBJECT

public:
    using SleepDevice::SleepDevice;

    [[nodiscard]] QList<QByteArray> buildCommands(std::shared_ptr<const int> durationMs) const override
    {
        return {SleepProtocol::encodeMs(*durationMs)}; // MetaT=int：用者自解 *durationMs（全栈裁补，onPreStart 透传）
    }

    [[nodiscard]] int expectedDurationMs(std::shared_ptr<const int> durationMs) const override
    {
        return *durationMs + StdSleepConfig::resendMarginMs;
    }

private:
    // [worker] RX 判齐口（返回 FramePtr——伪设备恒非 null：收到即齐）：到点帧即成品（帧内容 =
    // 实际睡眠时长的 encodeMs 编码——原样交付，消费者按需 decodeMs；无累积无判据）。
    // rs 一眼不看：无判齐参照（收到即齐）、无料斗（无累积）——形参在此纯属形制。
    [[nodiscard]] FramePtr onRX(const QByteArray &raw, std::shared_ptr<RunState>) override
    {
        return std::make_shared<const QByteArray>(raw); // 非 null = 齐，raw 即成品
    }
};
