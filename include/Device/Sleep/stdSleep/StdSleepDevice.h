#pragma once
#include <memory>
#include "Device/Sleep/SleepDevice.h" // 族根 SleepDevice（设备栈；构造即自连，同文件含 Session / Handle）

// ============================================================
// StdSleepConfig — std 睡眠伪设备常量店（官邸模式，对齐 HfnlConfig / SqafConfig）
//
// 伪设备的"型号"= 标准库，店里只有一条任务期常量。仪式虽小，三族形制统一：
// 读店的只有官邸，SleepTask 声明形参结构体 Config，官邸填好经工厂分发。
// ============================================================
namespace StdSleepConfig {
    // resend 超时须比实际等待长几秒：保证截止表到点（sleep 结束）先于 DeviceBase 的
    // onResendTimeout 触发，否则 resend 重发命令把表重置，永远等不完。
    static constexpr int resendMarginMs = 3000;
} // namespace StdSleepConfig

// ============================================================
// StdSleepDevice — 睡眠伪设备子类：子夹最高长官（对仗 SqafDevice / HfnlDevice）
//
// 工厂**非虚**（族根 SleepDevice 不设契约）：睡眠任务的唯一造点在装配根 RUNManager
// （成员即本具体型，直接点名调用），无"外部持族基引用造任务"的出借需求——对比
// SerialDevice / PcapDevice 的纯虚工厂，此处虚化零收益，不立空契约。
// ============================================================
class StdSleepDevice final : public SleepDevice
{
    Q_OBJECT

public:
    using SleepDevice::SleepDevice;

    // 任务创建：形参结构体现填现发（店 → SleepTask::Config）。
    [[nodiscard]] std::shared_ptr<SleepTask> makeSleepTask(const int durationMs) const
    {
        return std::make_shared<SleepTask>(
            SleepTask::Config{.resendMarginMs = StdSleepConfig::resendMarginMs}, durationMs);
    }
};
