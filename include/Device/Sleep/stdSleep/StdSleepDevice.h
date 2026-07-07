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
// 工厂**非虚**（族根 SleepDevice 不设契约）：睡眠任务的唯一造点在装配根 RUNManager
// （成员即本具体型，直接点名调用），无"外部持族基引用造任务"的出借需求，虚化零收益，
// 不立空契约。2026-07-07 三族同判：Pcap/Serial 的族基造任务点清零后工厂同样去虚收官邸
// （makeAcqTask→HfnlDevice、makeAngle/DirecTask→SqafDevice），两族根类消亡成别名——本类
// 当年的判据成了全族通则。
// ============================================================
class StdSleepDevice final : public SleepDevice
{
    Q_OBJECT

public:
    using SleepDevice::SleepDevice;

    // 任务创建：命令 + 看门狗现造现发（词典 encodeMs + 店里的余量 → 任务 ctor 实参）。
    // 命令即"等多少毫秒"（SleepSession 据此起截止表）；看门狗 = 等待时长 + resendMarginMs。
    [[nodiscard]] std::shared_ptr<SleepTask> makeSleepTask(const int durationMs) const
    {
        return std::make_shared<SleepTask>(QList<QByteArray>{SleepProtocol::encodeMs(durationMs)},
                                           durationMs + StdSleepConfig::resendMarginMs);
    }
};
