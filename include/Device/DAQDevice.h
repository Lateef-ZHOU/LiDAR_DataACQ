#pragma once
#include <QDateTime>
#include <QString>
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C>
#include "Device/DeviceBase/RunBase.h"    // StartFn / DoneFn / DeviceLock / CollectorLike

// ============================================================
// DAQDevice.h — **采集卡族**的两层，形制与 GMBDevice.h 逐条对仗（纯接口族基供擦除、模板族层
// 写一次样板、官邸继承族层）。族为何是**旁挂**而不串在设备链上、这么排付了哪两笔代价，见
// GMBDevice.h 头注，不重复。
//
// **本族的族口只有一条 acquire，而且收集器那侧没有族口**——这不是没写完，是两族的消费拓扑
// 本就不同：
//   · 云台的产物（实测作动量）**编排层要读**，故收集器那侧得有族级读口供下行转型；
//   · 采集卡的产物（一帧谱）**官邸自己消费**（onCollected 就地喂处理器 / 落盘 / 图表），编排
//     层只关心成没成。递到编排层的斗份额它根本不取材，自然也就没有族级读口可立。
// 故本文件只有官邸这一侧的族，收集器那一侧留空。
//
// **acquire 的参数集过了族级验收**（"无一字段是某成员填不出的"）：save / sessionTime / tag
// 两张卡都填得出。国实卡的 durationSec **不在此列**——它是那张卡自己的积分时长（编进它的启动
// 命令、并据以算看门狗），国耀卡是常发流，压根没有这个概念。它遂留在 HfnlDevice 自己身上，
// 由型号专属 UI 设定，不上族级。这条正是"族口只装交集"的一个实例。
// ============================================================

// ── DAQDeviceBase：采集卡族的**契约**（纯接口，不继承任何东西 = 编排层的擦除口）。
//    只两口。它比 GMBDeviceBase 单薄，但仍要立：编排层的任务形状是"一台云台配一台卡"，那两个
//    槽位的**静态类型**就是两族的族基——族由槽位给出，不必在运行期问"你是哪族"（要是塞进一个
//    异构名单再靠标签或 dynamic_cast 反问，就是把编译期已知的事推到了运行期，还得多写"问错了
//    怎么办"）。
class DAQDeviceBase
{
public:
    // 交出 DeviceBase 面（族模板层一行实现）。**旁挂形制的必需口**，理由见 GMBDeviceBase。
    [[nodiscard]] virtual DeviceBase &device() noexcept = 0;

    // 下单：把"采一帧"装订成一支启动闭包。
    // 调用面 `co_await RunAwaiter{daq.device(), daq.acquire(...)}`。
    // 三个参数都是**后处理的出处**（要不要落盘 / 这一轮的会话时刻 / 落盘指纹），采集本身的
    // 参数（积分时长、增益、卡的形状）是型号自己的事，不经本口。
    [[nodiscard]] virtual StartFn acquire(bool save, QDateTime sessionTime, QString tag) = 0;

protected:
    DAQDeviceBase() = default;
    ~DAQDeviceBase() = default; // 非虚 + protected：本类从不拥有对象，理由同 GMBDeviceBase
};

// ── DAQDevice<HandleT, CollectorT>：采集卡族的**实现层**（模板 = 族级样板写一次）。
//    与 GMBDevice 同形：QObject 那条基写在前，族接口旁挂在后；`device()` 一行兑现，族口
//    acquire 在此 final 收管线，可变点 makeAcqCollector 私有虚下放型号。
template <HandleLike HandleT, CollectorLike CollectorT>
class DAQDevice : public Device<HandleT, CollectorT>, public DAQDeviceBase
{
protected:
    using Base = Device<HandleT, CollectorT>;
    using Base::Base;

public:
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final + **公开**，理由同 GMBDevice::moveTo：族基上它就是公开契约，覆写降级成
    // 私有会按静态类型把拿具体官邸的调用点挡在门外）。
    [[nodiscard]] StartFn acquire(bool save, QDateTime sessionTime, QString tag) final
    {
        return this->order(this->makeAcqCollector(save, sessionTime, tag));
    }

private:
    // **型号唯一要填的一口**：照这三样 + 自家出生属性（国实卡的 durationSec、国耀卡的 geo）
    // 造一只斗。私有虚 = NVI 可变点；返具体收集器型，故必须住在模板层。
    [[nodiscard]] virtual CollectorT makeAcqCollector(bool save, const QDateTime &sessionTime,
                                                      const QString &tag) const = 0;
};
