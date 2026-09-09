#pragma once
#include "Algorithm/SO3.h"                // Actuation（作动量）/ GimbalModel（装配模型）
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C>
#include <memory>
#include "Device/GMBCollector.h"          // 本族收集器契约 + GMBCollectorLike 钉扣
#include "Device/DeviceBase/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike

// ============================================================
// GMBDevice.h — **云台族**的两层：纯接口族基 GMBDeviceBase（编排层拿的就是它）+ 模板族层
// GMBDevice<HandleT, CollectorT>（族级实现写一次）。
//
// **为什么要有族，以及族分在哪**：编排层要能对"任意型号、任意台数"的云台下单，那就得有一个
// 能同时指向 SqafDevice 与 McztDevice 的指针 —— 即类型擦除，即非模板基类。而"是云台还是采集
// 卡"这件事编排层**必须**知道（任务的形状就是"一台云台配一台卡"），"是哪个型号"则**不该**
// 知道（知道了就被型号污染，加一个型号就要改编排层）。族基正落在这两句话之间。
//
// **族是旁挂的，不串在设备链上**（2026-09-06 用户定案）：
//     GMBDeviceBase（不继承任何东西）
//     Device<HandleT, CollectorT> : DeviceBase : QObject      ← 机制链，一个字不动
//     GMBDevice<HandleT, CollectorT> : Device<H,C>, GMBDeviceBase   ← 在此汇合
//     官邸 : GMBDevice<...>
// **不菱形**：族基不继承 DeviceBase，故官邸只有一份 DeviceBase 子对象。**QObject 也只有一份**
// （Qt 禁止多重继承 QObject；族基不是 QObject，且 QObject 那条基必须写在前面）。
// 代价一：族基指针够不到锁与停机（`tryLock` / `stop` 是 DeviceBase 的），故本类留一口
// `device()` 交出自己的 DeviceBase 面，由族模板层一行实现。
// 代价二：族基永远不能是 QObject，**族级信号这条路结构性关闭**。将来若要"云台到位了"这类族级
// 信号，只能挂在官邸或另开一个非 QObject 的观察者口。
// （曾短暂做成串链形 `Device<H,C,BaseT=GMBDeviceBase>`：单链、族基指针免费上行、族基还能带
// Q_OBJECT。用户裁定不走——机制层的基类可配置这件事本身不可接受，且那套形制在本仓库无先例、
// 扩展性未知。两条代价遂如上明码记账。）
//
// **族口只装交集**：两族共有的动作才进族基。MCZT 的扇扫 / 循环、sqaf 的方向键连动都不在此
// （族口带上它们，另一台就填不出参数——族级验收条件是"无一字段是某成员填不出的"）。要用型号
// 专有能力，得由认识型号的那层下单（型号专属 Dock，或一条明说"这条任务认 Mczt"的专用编排）。
// 这不是漏洞，是换取"任意型号任意台数"的价钱。
// ============================================================

// ── GMBDeviceBase：云台族的**契约**（纯接口，不继承任何东西 = 编排层的擦除口）。
//    三口都不碰 HandleT，故本类不必是模板：
//      · device —— 交出自己的 DeviceBase 面。**旁挂形制的必需口**：编排层拿族基指针要下单
//        要加锁（TryLock 收 DeviceBase&）、要停机（等待器撤单调 DeviceBase 的虚口），而族基
//        不在那条链上，只能由实现方把 this 交出来。
//      · moveTo —— **下单 = 交出一只斗**（数据，不是行为）。编排层把它连同本族基一起交给
//        `RunAwaiter<GMBDeviceBase>`。
//      · begin  —— 启动那只斗。等待器在挂起成立后调它一次；返"设备收不收"。
//        （2026-09-09：这两口从前是一口 `moveTo -> StartFn`，返的是一支擦除闭包。等待器改按族
//        模板化后族基本身就是可存的类型，闭包遂无处可用，单据由行为变回数据。）
//      · model  —— 装配模型。RunPlan 的逆运动学要它（哪几根轴、什么轴序、作动范围多少），
//        那是**官邸的静态知识**，收集器一个字都答不上来——这也正是"分族只分 Collector"不够
//        的地方：族切在两处，产物形制归收集器，建造术与族级常识归官邸这一侧。
class GMBDeviceBase
{
public:
    // 本族的收集器基（`RunAwaiter<GMBDeviceBase>` 由此取账本的元素型——族基是非模板类，
    // 故这条别名就是等待器"存得下"的全部依据）。
    using CollectorBase = GMBCollector;

    // 交出 DeviceBase 面（族模板层一行实现：`return *this;` 走隐式上行）。
    [[nodiscard]] virtual DeviceBase &device() noexcept = 0;

    // 下单：把"去这个作动量"造成一只斗交出来。调用面 `co_await RunAwaiter{gmb, gmb.moveTo(t)}`。
    // 非 const：造斗要读官邸的可变出生属性（如型号侧默认速度），且下单本就不是只读动作。
    // 返族基份额而非具体型：族基是非模板的，具体型在此必须擦掉——**擦到族基为止**，编排层的
    // 账本遂族级有型（`RunResults` 直接交回 `shared_ptr<const GMBCollector>`）。
    [[nodiscard]] virtual std::shared_ptr<const GMBCollector> moveTo(const Actuation &target) = 0;

    // 启动一只本族的斗（等待器在挂起成立后调）。返 false = 设备不收（被占 / 未连 / 正忙 /
    // 斗不是本型号的）。回调按族级形参收，交进机制层时隐式换壳（上行，恒安全）。
    [[nodiscard]] virtual bool begin(const std::shared_ptr<const GMBCollector> &proto,
                                     DoneFn<GMBCollector> done,
                                     const std::weak_ptr<const DeviceLock> &lock) = 0;

    // 本台云台的装配模型（轴序 / 符号 / 作动范围）。const：纯查询。
    [[nodiscard]] virtual const GimbalModel &model() const = 0;

protected:
    GMBDeviceBase() = default;
    // **非虚 + protected**：本类从不拥有对象，编排层只借指针（设备本体归装配根值持有）。
    // protected 封死 `delete (GMBDeviceBase *)p`，非虚遂安全——同 Collector 的判例。
    ~GMBDeviceBase() = default;
};

// ── GMBDevice<HandleT, CollectorT>：云台族的**实现层**（模板 = 族级样板写一次）。
//    **QObject 那条基必须写在前面**（Qt 规矩），族接口旁挂在后。
//    干的活两件：把 `device()` 一行兑现；把 moveTo 那支闭包的骨架收在这里，四家官邸不必各抄
//    一遍。骨架里除了"造哪只斗"以外全是通用管线（完成回调怎么接、锁令牌怎么传、设备收不收），
//    而那些是**机制层的词汇，官邸本不该认识**。于是官邸的义务降成一句"给我一只斗"。
//    形制即 NVI：族口 moveTo 在此 final，可变点 makeMoveCollector 私有虚下放型号。
template <HandleLike HandleT, GMBCollectorLike CollectorT>
class GMBDevice : public Device<HandleT, CollectorT>, public GMBDeviceBase
{
protected:
    using Base = Device<HandleT, CollectorT>;
    using Base::Base; // 构造实参一路转发到 DeviceBase（statusBar + parent）

public:
    // 旁挂形制的接线：本类**是**一台 Device，故 `*this` 隐式上行即得 DeviceBase 面。
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final：管线是族级不变量，型号无权改）。本口只剩"造哪只斗"这一个决定，
    // 造完即入堆交出——份额一路只读上行，等待器与设备各持一份。
    // **公开而非私有**：它在族基上就是公开契约，拿具体官邸引用的调用点（型号专属 Dock）同样
    // 有资格调——覆写降级成私有会让访问检查按静态类型把它们挡在门外。NVI 的私有是给**可变
    // 点**留的，不是给族口留的。
    [[nodiscard]] std::shared_ptr<const GMBCollector> moveTo(const Actuation &target) final
    {
        return this->order(this->makeMoveCollector(target));
    }

    // **型号专有下单的入口**（族口装不下的动作：方向键连动 / 扇扫 / 循环）——把一只具体斗入堆
    // 成族份额。名字与语义都留自 2026-09-06 的 `Device::order`，只是那时它返一支 `StartFn`
    // 闭包，如今返数据：`co_await RunAwaiter{ptz, ptz.order(ptz.makeCollector(meta))}`。
    // 住在族模板层而非 Device：份额要按**族基**交出（等待器的账本是族级有型的），而 Device
    // 不认识族。
    [[nodiscard]] std::shared_ptr<const GMBCollector> order(CollectorT proto) const
    {
        return std::make_shared<const CollectorT>(std::move(proto));
    }

    // 启动：族基份额下行转回本型号，再转机制层的 start。
    // **这次转型恒真**：斗只可能来自本族口（moveTo）或本官邸的具名造斗口，两者都产本型号的斗。
    // 转不中就返 false = 拒收 = 等待器整批判败 = 协程报失败——**是响的**，不是静默丢帧。
    [[nodiscard]] bool begin(const std::shared_ptr<const GMBCollector> &proto,
                             DoneFn<GMBCollector> done,
                             const std::weak_ptr<const DeviceLock> &lock) final
    {
        const auto p = std::dynamic_pointer_cast<const CollectorT>(proto);
        return p && this->start(*p, std::move(done), lock);
    }

private:
    // **型号唯一要填的一口**：照本次目标造一只斗（速度等型号侧默认值就地取自家宪法）。
    // 私有虚 = NVI 可变点（派生只实现、不调用）。返具体收集器型，故必须住在模板层。
    [[nodiscard]] virtual CollectorT makeMoveCollector(const Actuation &target) const = 0;
};
