#pragma once
#include <utility>
#include <QDateTime>
#include <QString>
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C,BaseT> / RunItem
#include "Device/DeviceBase/RunBase.h"    // StartFn / DoneFn / DeviceLock / CollectorLike

// ============================================================
// DAQDevice.h — **采集卡族**的两层，形制与 GMBDevice.h 逐条对仗（族基非模板供擦除、族层模板
// 写一次样板、官邸继承族层）。链的顺序为何只能这么排，见 GMBDevice.h 与 DeviceBase.h 的
// BaseT 注，不重复。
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

// ── DAQDeviceBase：采集卡族的**契约**（非模板 = 编排层的擦除口）。
//    目前只一口。它比 GMBDeviceBase 单薄，但仍要立：编排层的任务形状是"一台云台配一台卡"，
//    那两个槽位的**静态类型**就是两族的族基——族由槽位给出，不必在运行期问"你是哪族"（要是
//    塞进一个异构名单再靠标签或 dynamic_cast 反问，就是把编译期已知的事推到了运行期，还得
//    多写"问错了怎么办"）。锁与停机同样直接来自 DeviceBase。
class DAQDeviceBase : public DeviceBase
{
public:
    using DeviceBase::DeviceBase;

    // 下单：把"采一帧"装订成一支启动闭包。调用面 `RunItem acq{daq, daq.acquire(...)}`。
    // 三个参数都是**后处理的出处**（要不要落盘 / 这一轮的会话时刻 / 落盘指纹），采集本身的
    // 参数（积分时长、增益、卡的形状）是型号自己的事，不经本口。
    [[nodiscard]] virtual StartFn acquire(bool save, QDateTime sessionTime, QString tag) = 0;
};

// ── DAQDevice<HandleT, CollectorT>：采集卡族的**实现层**（模板 = 族级样板写一次）。
//    与 GMBDevice 同形：族口 acquire 在此 final 收管线，可变点 makeAcqCollector 私有虚下放型号。
template <HandleLike HandleT, CollectorLike CollectorT>
class DAQDevice : public Device<HandleT, CollectorT, DAQDeviceBase>
{
protected:
    using Base = Device<HandleT, CollectorT, DAQDeviceBase>;
    using Base::Base;

private:
    [[nodiscard]] StartFn acquire(bool save, QDateTime sessionTime, QString tag) final
    {
        return [this, save, sessionTime = std::move(sessionTime), tag = std::move(tag)](
                   DoneFn done, const std::weak_ptr<const DeviceLock> &lock)
        { return this->start(this->makeAcqCollector(save, sessionTime, tag), std::move(done), lock); };
    }

    // **型号唯一要填的一口**：照这三样 + 自家出生属性（国实卡的 durationSec、国耀卡的 geo）
    // 造一只斗。私有虚 = NVI 可变点；返具体收集器型，故必须住在模板层。
    [[nodiscard]] virtual CollectorT makeAcqCollector(bool save, const QDateTime &sessionTime,
                                                      const QString &tag) const = 0;
};
