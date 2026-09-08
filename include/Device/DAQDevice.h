#pragma once
#include <QDateTime>
#include <QString>
#include <memory>
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C>
#include "Device/DAQCollector.h"          // 本族收集器标签（consume 的成品那一半）
#include "Device/GMBCollector.h"          // 云台族收集器（consume 的朝向那一半）
#include "Device/DeviceBase/RunBase.h"    // StartFn / DoneFn / DeviceLock / CollectorLike

// ============================================================
// DAQDevice.h — **采集卡族**的两层，形制与 GMBDevice.h 逐条对仗（纯接口族基供擦除、模板族层
// 写一次样板、官邸继承族层）。族为何是**旁挂**而不串在设备链上、这么排付了哪两笔代价，见
// GMBDevice.h 头注，不重复。
//
// **族口两条：acquire 下单、consume 消费**（2026-09-06）。收集器那一侧**没有**族基，与云台族
// 不对称——那不是漏写，是两族的消费拓扑本就不同：
//   · 云台的产物（实测作动量）**编排层要读**，故有 GMBCollector 供下行转型；
//   · 采集卡的产物（一帧谱）**官邸自己消费**，编排层只判成败、不取材。递到它手里的斗份额它
//     原样递回来（consume 的 self），一个字都不解，自然也就没有族级读口可立。
//
// **acquire 零参 / 落盘参数改走 consume**：下单只说"采一帧"。采集参数（积分时长、增益、卡的
// 形状）是型号自己的事（国实卡的 durationSec 编进启动命令并据以算看门狗，国耀卡是常发流压根
// 没这概念，故它落在 HfnlDevice 的出生属性上，不上族级——"族口只装交集"的一个实例）；而
// **落盘是消费侧的事，不是采集侧的事**，save / sessionDir 遂从斗里搬到 consume 的形参上，两卡
// 的收集器指示区随之只剩自家那一件。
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

    // 下单：把"采一帧"装订成一支启动闭包。**零参**——采集本身的参数（积分时长、增益、卡的
    // 形状）是型号自己的事，落盘的参数是**消费侧**的事（见 consume），下单只说"采一帧"。
    // 调用面 `co_await RunAwaiter{daq.device(), daq.acquire()}`。
    [[nodiscard]] virtual StartFn acquire() = 0;

    // 消费一帧：**编排层把两只斗一起交回来**（2026-09-06 取代原先 Device::onCollected 的自动
    // 投帧）。为什么非这么不可：一帧指向世界的哪个方向，是**云台的产物**，从前经采集卡的
    // AcqMeta 传是错层；而协程是全栈唯一同时握着两只斗的地方。
    //   · lock —— 本帧令牌，本口验锁后才受理（下单走 start 有闲忙门把关，本口是直呼，
    //     不验就等于给别的模块开了一条绕过锁往处理器塞数据的路）；
    //   · self —— 本卡这次收齐的斗。**收族标签而不是 Collector**：pose 那一半也是斗，两个
    //     形参若同型，传反了编译器一声不吭。族层再下行转型到自家具体型，官邸不必自己判；
    //   · pose —— 同一束的云台斗，**可空**（单卡测试没有云台）。空 = 朝向未知：照常抽谱 /
    //     画图 / 落盘，只是这一束参与不了风廓线反演；
    //   · save / sessionDir —— 落盘开关与本组的会话目录（编排层算好，斗里不再背这两样）；
    //   · sync —— **风廓线同步位**：一位 bool，"攒够一组了，就用环里现有的 N 束反演一次"。
    //     取代原先 ProfilePhase 的 First/Middle/Last 三值——环形数组自覆盖，起组不必清空，
    //     于是只剩"末束"这一件事要说。
    virtual void consume(const std::weak_ptr<const DeviceLock> &lock,
                         const std::shared_ptr<const DAQCollector> &self,
                         const std::shared_ptr<const GMBCollector> &pose, bool save,
                         const QString &sessionDir, bool sync) = 0;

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
    [[nodiscard]] StartFn acquire() final { return this->order(this->makeAcqCollector()); }

    // 族口 consume 的**共有收尾一次写定**（NVI 的皮）：验锁 + 下行转型到自家斗型，两件都是
    // 族级不变量，官邸不必各写一遍、也不该有权改。转型每次 run 只发生一回，不在热路径上
    // （热路径是 feed，每包一次，那里是虚派发零转型）。
    void consume(const std::weak_ptr<const DeviceLock> &lock,
                 const std::shared_ptr<const DAQCollector> &self,
                 const std::shared_ptr<const GMBCollector> &pose, const bool save,
                 const QString &sessionDir, const bool sync) final
    {
        if (!this->lockMatches(lock))
            return; // 锁不对：不受理（本口是直呼，没有 start 的闲忙门替它把关）
        // **本关只管"哪一张卡"**（"云台还是采集卡"已由形参类型 DAQCollector 在编译期挡下）。
        // 单卡时它恒成功；多卡时"A 卡的斗递给 B 卡"是真会发生的，故留着——代价一个分支/run。
        auto c = std::dynamic_pointer_cast<const CollectorT>(self);
        if (!c)
            return; // 不是自家的斗：静默丢（编排层递错了，本层不猜）
        onConsume(std::move(c), pose, save, sessionDir, sync);
    }

private:
    // **型号要填的两口**（私有虚 = NVI 可变点）：
    //   · makeAcqCollector —— 照自家出生属性（国实卡的 durationSec、国耀卡的 geo）造一只斗。
    //     返具体收集器型，故必须住在模板层。
    //   · onConsume —— 把成品喂给自己的处理器 / 图表 / 落盘。
    [[nodiscard]] virtual CollectorT makeAcqCollector() const = 0;
    virtual void onConsume(std::shared_ptr<const CollectorT> self,
                           const std::shared_ptr<const GMBCollector> &pose, bool save,
                           const QString &sessionDir, bool sync) = 0;
};
