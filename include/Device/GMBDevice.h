#pragma once
#include <memory>
#include <utility>
#include "Algorithm/SO3.h"                  // Actuation（作动量）/ GimbalModel（装配模型）
#include "Device/DeviceBase/DeviceBase.h"   // DeviceBase / Device<H,C,BaseT> / RunItem
#include "Device/DeviceBase/RunBase.h"      // StartFn / DoneFn / DeviceLock / CollectorLike

// ============================================================
// GMBDevice.h — **云台族**的两层：非模板族基 GMBDeviceBase（编排层拿的就是它）+ 模板族层
// GMBDevice<HandleT, CollectorT>（族级实现写一次）。
//
// **为什么要有族，以及族分在哪**：编排层要能对"任意型号、任意台数"的云台下单，那就得有一个
// 能同时指向 SqafDevice 与 McztDevice 的指针 —— 即类型擦除，即非模板基类。而"是云台还是采集
// 卡"这件事编排层**必须**知道（任务的形状就是"一台云台配一台卡"），"是哪个型号"则**不该**
// 知道（知道了就被型号污染，加一个型号就要改编排层）。族基正落在这两句话之间。
//
// **链的顺序是被三件事卡死的**（见 DeviceBase.h 的 BaseT 注）：族基必须非模板（擦除）、
// 机制层必须是模板（持具体 Handle 与收集器型）、官邸必须继承机制层（覆写其私有虚口）。
// 三者一叠只剩一条排法：
//     DeviceBase → GMBDeviceBase → GMBDevice<HandleT, CollectorT> → 官邸
// 连接方式在**族基之下**才被选定，所以族基压根不必认识 HandleT ——这与 DeviceBase 本身不认识
// HandleT、下面却同时挂着 pcap 与串口两条线，是同一手法。
//
// **族口只装交集**：两族共有的动作才进族基。MCZT 的扇扫 / 循环、sqaf 的方向键连动都不在此
// （族口带上它们，另一台就填不出参数——族级验收条件是"无一字段是某成员填不出的"）。要用型号
// 专有能力，得由认识型号的那层下单（型号专属 Dock，或一条明说"这条任务认 Mczt"的专用编排）。
// 这不是漏洞，是换取"任意型号任意台数"的价钱。
// ============================================================

// ── GMBDeviceBase：云台族的**契约**（非模板 = 编排层的擦除口）。
//    两口都不碰 HandleT，故本类不必是模板：
//      · moveTo —— 下单口。返 StartFn 而非 RunItem：RunItem 四门焊死、住协程帧，返不出来；
//        它恰恰只需要一支启动闭包 + 一个 DeviceBase &，两样本类都给得出。
//      · model  —— 装配模型。RunPlan 的逆运动学要它（哪几根轴、什么轴序、作动范围多少），
//        那是**官邸的静态知识**，收集器一个字都答不上来——这也正是"分族只分 Collector"不够
//        的地方：族切在两处，产物形制归收集器，建造术与族级常识归官邸这一侧。
//    锁与停机不在本类：那是 DeviceBase 的 tryLock / stop，编排层拿 GMBDeviceBase * 一路够得着
//    （族基派生自它）——这正是族基串进链里、而不是做旁挂纯接口的收益。
class GMBDeviceBase : public DeviceBase
{
public:
    using DeviceBase::DeviceBase;

    // 下单：把"去这个作动量"装订成一支启动闭包。调用面 `RunItem move{gmb, gmb.moveTo(t)}`。
    // 非 const：造斗要读官邸的可变出生属性（如型号侧默认速度），且下单本就不是只读动作。
    [[nodiscard]] virtual StartFn moveTo(const Actuation &target) = 0;

    // 本台云台的装配模型（轴序 / 符号 / 作动范围）。const：纯查询。
    [[nodiscard]] virtual const GimbalModel &model() const = 0;
};

// ── GMBDevice<HandleT, CollectorT>：云台族的**实现层**（模板 = 族级样板写一次）。
//    干的活只有一件：把 moveTo 那支闭包的骨架收在这里，四家官邸不必各抄一遍。
//    骨架里除了"造哪只斗"以外全是通用管线（完成回调怎么接、锁令牌怎么传、设备收不收），
//    而那些是**机制层的词汇，官邸本不该认识**。于是官邸的义务降成一句"给我一只斗"。
//    形制即 NVI：族口 moveTo 在此 final，可变点 makeMoveCollector 私有虚下放型号。
template <HandleLike HandleT, CollectorLike CollectorT>
class GMBDevice : public Device<HandleT, CollectorT, GMBDeviceBase>
{
protected:
    using Base = Device<HandleT, CollectorT, GMBDeviceBase>;
    using Base::Base; // 构造实参一路转发到 DeviceBase（statusBar + parent）

private:
    // 族口落地（final：管线是族级不变量，型号无权改）。捕 this 与目标按值：闭包由 RunItem
    // 持有，而 RunItem 住协程帧、寿命短于设备，故捕 this 安全（同模板 ctor 那支捕 &dev）。
    [[nodiscard]] StartFn moveTo(const Actuation &target) final
    {
        return [this, target](DoneFn done, const std::weak_ptr<const DeviceLock> &lock)
        { return this->start(this->makeMoveCollector(target), std::move(done), lock); };
    }

    // **型号唯一要填的一口**：照本次目标造一只斗（速度等型号侧默认值就地取自家宪法）。
    // 私有虚 = NVI 可变点（派生只实现、不调用）。返具体收集器型，故必须住在模板层。
    [[nodiscard]] virtual CollectorT makeMoveCollector(const Actuation &target) const = 0;
};
