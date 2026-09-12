#pragma once
#include "Algorithm/SO3.h"                // WorldModel / GimbalModel（位姿即模型实例）
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C>
#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <QList>
#include "Device/GMBCollector.h"          // 本族收集器契约 + GMBCollectorLike 钉扣
#include "Device/DeviceBase/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike

// ============================================================
// GMBDevice.h — **云台族**的两层：纯接口族基 GMBDeviceBase（编排层拿的就是它）+ 模板族层
// GMBDevice<HandleT, CollectorT, ModelT>（族级实现写一次）。
//
// **为什么要有族，以及族分在哪**：编排层要能对"任意型号、任意台数"的云台下单，那就得有一个
// 能同时指向 SqafDevice 与 McztDevice 的指针 —— 即类型擦除，即非模板基类。而"是云台还是采集
// 卡"这件事编排层**必须**知道（任务的形状就是"一台云台配一台卡"），"是哪个型号"则**不该**
// 知道（知道了就被型号污染，加一个型号就要改编排层）。族基正落在这两句话之间。
//
// **族是旁挂的，不串在设备链上**（2026-09-06 用户定案）：
//     GMBDeviceBase（不继承任何东西）
//     Device<HandleT, CollectorT> : DeviceBase : QObject      ← 机制链，一个字不动
//     GMBDevice<HandleT, CollectorT, ModelT> : Device<H,C>, GMBDeviceBase, ModelT  ← 在此汇合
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
//      · setMounting / solve —— 安装标定与世界↔云台换算。**非虚，就地实现**（2026-09-12）：
//        每台云台对"我架在哪"的处理一模一样，逆运动学本身又早已归了 GimbalModel 的子类，
//        中间这一层没有任何按型号分岔的余地。唯一的变量是"用哪台 model"，那才是可变点。
//      · model（私有虚）—— 本族**唯一的几何可变点**：官邸交出自己的装配模型，换算由本类
//        就地做完。它是官邸的静态知识，收集器一个字都答不上来——这也正是"分族只分
//        Collector"不够的地方：族切在两处，产物形制归收集器，族级常识归官邸这一侧。
//
// **本类因此不再是纯接口**（代价明码）：它多了一个 `mounting_` 数据成员与两个带实现的非虚
// 公开口。换来的是三个虚口收成一个——从前 setMounting / solve / model 各一道虚派发，而前两
// 者**没有一个官邸覆写过**，那两道虚纯是为了让非模板的族基够得着住在模板层的数据。数据搬
// 下来，虚就不必存在了。
class GMBDeviceBase
{
public:
    // 本族的收集器基（`RunAwaiter<GMBDeviceBase>` 由此取账本的元素型——族基是非模板类，
    // 故这条别名就是等待器"存得下"的全部依据）。
    using CollectorBase = GMBCollector;

    // 交出 DeviceBase 面（族模板层一行实现：`return *this;` 走隐式上行）。
    [[nodiscard]] virtual DeviceBase &device() noexcept = 0;

    // ── 安装标定：这台云台架在什么斜面上 ───────────────────────────────────────────
    // **它是设备的属性，不是任务的参数**（2026-09-11 从编排层搬来）：云台架好就不动，直到重新
    // 架设；而从前它每次采集都由 UI 经 RunPlan 递一遍，是"per-device 的事实当 per-run 参数传"。
    // 形参是**世界系作动量**（三正交轴虚拟云台的 {方位, 高度, 翻滚}），即基座零位的朝向。
    // **这三个数都当真**：基座的翻滚是实打实的物理，歪着架就会让同一组 pan/tilt 指到别处去。
    // 出生态是水平正北架设（全零），故没标定过也跑得动——只是世界系与云台系重合。
    // **非虚**：存一个数而已，没有按型号分岔的余地。
    void setMounting(const WorldModel &zeroPose) { mounting_ = zeroPose; }

    // ── 排一批世界目标的**行进顺序**（顺带校验）────────────────────────────────────
    // 空 = 其中有够不着的 ⇒ **整批作废**，而且是在任何东西动起来之前就报的——这正是建表这
    // 一步存在的主要理由（关节作动范围是装配模型的职责，如为保持世界水平需负俯仰）。
    //
    // **为什么排序归设备**（2026-09-12 用户裁定）：排序键是**云台系**的第一根轴，而世界角换
    // 云台角要安装标定——那是本设备的私有属性。建表方若自己排，就得先把标定与装配模型都要
    // 出去，两样都是设备内政。让设备自己排，它一样都不必交。
    // （代价明码：本口于是既校验又排序，两件事挤在一个返回值里。分成两口的话建表方要把同一
    //  批目标算两遍——反解不便宜，且"校验过的"与"排好的"是同一批东西，拆开反而要它自己对账。）
    //
    // **为什么不按世界方位角排**：本云台无滑环，要紧的是那道**切口**落在哪。安装只要绕方位
    // 转一下，世界角与云台角的环序虽同、相位却被挪走了；安装再带上俯仰或翻滚，那个映射连单调
    // 都不是。故排序键必须是云台系的。
    // **入库的仍是世界朝向**：协程拿到什么就 `moveTo(什么)`，而 `moveTo` 收世界角。排的是一套、
    // 存的是另一套，两者不同源——这是本口最容易读错的一点。
    [[nodiscard]] std::optional<QList<WorldModel>> sortTargets(QList<WorldModel> targets) const
    {
        QList<std::pair<double, WorldModel>> keyed; // {云台第一轴（排序键）, 世界朝向（入库）}
        keyed.reserve(targets.size());
        for (auto &t : targets)
        {
            const auto act = solve(t);
            if (!act)
                return std::nullopt; // 够不着 → 整批作废
            // 按**轴序**读：本层拿到的是擦除过的 GimbalModel，不知道型号，故不能问"pan"。
            // "第一根轴就是转圈那根"对任何云台都成立（PoE 的轴序即装配顺序）。
            keyed.emplace_back(act->axis(0).value(), std::move(t));
        }
        std::sort(keyed.begin(), keyed.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });

        QList<WorldModel> sorted;
        sorted.reserve(keyed.size());
        for (auto &k : keyed)
            sorted.push_back(std::move(k.second));
        return sorted;
    }

    // 下单：把"指向世界的这个方向"造成一只斗交出来。
    // 下单：把"指向世界的这个方向"造成一只斗交出来。
    // 调用面 `co_await RunAwaiter{gmb, gmb.moveTo(world)}`。
    // **收的是世界角，不是作动量**（2026-09-11 改）：换算连同安装标定一并归本族，调用方遂不必
    // 认识 GimbalModel，也不必知道这台云台架得正不正。
    // **够不着就返空份额**：`begin` 随即拒收 → 等待器整批判败 → 协程报失败，是响的。建表方
    // 若想早知道，先用 `solve` 问一遍即可（那正是它排序时顺手要算的）。
    // 非 const：造斗要读官邸的可变出生属性（如型号侧默认速度），且下单本就不是只读动作。
    // 返族基份额而非具体型：族基是非模板的，具体型在此必须擦掉——**擦到族基为止**，编排层的
    // 账本遂族级有型（等待器直接交回一支 `shared_ptr<const GMBCollector>` 的名单）。
    [[nodiscard]] virtual std::shared_ptr<const GMBCollector> moveTo(const WorldModel &worldTarget) = 0;

    // 启动一只本族的斗（等待器在挂起成立后调）。返 false = 设备不收（空斗 / 被占 / 未连 / 正忙）。
    // **本口是协议转换，不是薄转发**：机制层的启动口按 `Device` 的模板实参说话，而编排层只认
    // 族基——两套词汇之间要有一道翻译，翻译落在族层。这是"擦到族基为止"这条选择的账面成本。
    [[nodiscard]] virtual bool begin(const std::shared_ptr<const GMBCollector> &proto,
                                     DoneFn<GMBCollector> done,
                                     const std::weak_ptr<const DeviceLock> &lock) = 0;

    // 停机 / 撤单（等待器析构时对未结的单调）。**与 begin 同一笔账**：编排层只认族基，而停机
    // 口住 DeviceBase——族基不在那条链上（旁挂形制），故也要一道族级的口，不必再经 `device()`。
    // 可反复调用（幂等）：对交付 / 取消 / 拒收回滚三条出路一视同仁。
    virtual void stop(const std::weak_ptr<const DeviceLock> &lock) = 0;

protected:
    // 世界目标 → 本台云台的作动量：**安装标定 + 逆运动学一口算完**。
    //     R_云台 = R_安装⁻¹ · R_世界(目标)，再由本型号的装配模型反解。
    // **世界系本身也是一台云台**（三正交轴虚拟云台，见 WorldModel）：安装标定与世界目标都是
    // 它的作动量，故两者都经同一个 `toOrientation` 变成朝向，减法就是一次矩阵乘。
    // 空 = **够不着**（关节作动范围是 GimbalModel 的职责，如为保持世界水平需负俯仰）。
    //
    // **非虚，且算法不在这儿**：真逆运动学住 `GimbalModel::toAngles`，各装配模型自写闭式；
    // 本口只做"减去安装姿态"这一次矩阵乘，然后把活交给 model。中间这一层没有型号差异。
    //
    // **世界目标的第三个分量（翻滚）给多少都一样**：指向是 S² 上的一点、朝向是 SO(3) 上的一点，
    // 同一指向的全部朝向构成一个陪集 R·SO(2)，而 SO(3)/SO(2) ≅ S²——翻滚正是那根纤维的坐标。
    // `intrinsicXYZ` 提取的前两个角只读 E 的第三列，而内旋 XYZ 乘积的第三列与第三个角无关，
    // 故本口算出来的 {pan, tilt} 对目标翻滚恒不敏感（零安装与三组倾斜安装均已数值核过）。
    // 反过来**云台自己的翻滚不是自由量而是被钉死的**：双轴只有两个自由度，指向用掉两个就没得
    // 剩——基座水平时它恒为 0，基座一歪它就成了 pan/tilt 的一个确定函数，且无法选择。
    // 对一束激光无所谓（光没有翻滚）；换成有朝向的载荷（相机像旋、偏振轴）这一条就要命。
    //
    // **私有**（2026-09-12）：它一度是公开族口，供建表方当校验器与排序键用；而那两件事如今
    // 由 `sortTargets` 一口给全，本口遂零外部客户。UI 侧压根不需要它——UI 只调 `moveTo`，
    // 拿一只斗或一个空，它要一台 GimbalModel 干什么呢。
    [[nodiscard]] std::unique_ptr<GimbalModel> solve(const WorldModel &worldTarget) const
    {
        return model().solvedFrom(mounting_.toOrientation().inverse()
                                  * worldTarget.toOrientation());
    }

private:
    // **本族唯一的几何可变点**（NVI：私有虚，派生只实现、不调用）：本台云台的装配模型——
    // 轴序、符号、作动范围。换算由上面的 solve 做完。
    // （2026-09-11 从族口降为私有：它唯一的族级消费者是 RunPlan，而换算既已在族内做完，
    //  编排层就完全不必认识 GimbalModel 了。2026-09-12 随 solve 一同下沉到本类。）
    //
    // **它今天是一层转发皮，而且只写一遍**（族模板层 `return *this;`）：设备自 2026-09-12
    // 起**继承**自己的装配模型，本口只是把那个基类子对象交出来。留着它是因为族基是
    // **非模板**的，接不住 ModelT——除非族基自己也继承 GimbalModel，而那会与官邸那条继承
    // 路径撞成菱形（得上虚拟继承，本仓无先例、且为一层皮不值）。擦除要一道虚派发，这就是那一道。
    [[nodiscard]] virtual const GimbalModel &model() const = 0;

    // 安装标定 [主]：基座零位在世界系中的朝向。出生态全零 = 水平正北架设。
    // **住族基而非模板层**：它不依赖 HandleT / CollectorT，而 solve 要用它——数据留在模板层
    // 正是从前那两道虚派发的唯一起因。
    WorldModel mounting_; // 裸构造 = 归零位 = 水平正北架设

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
// **机制层只认族基**（2026-09-12）：`Device<HandleT, GMBCollector>`，不再是具体收集器型。
// 换来的是 `begin` 里那次 `dynamic_pointer_cast` 整口消失；付出的是热路径（`feed`）上的虚派发
// 不再有被去虚化的可能。这笔账划算，理由有二：
//   · **去虚化本来就未必发生**——`Collector::feed` 是非虚皮，它体内对 `settled()` / `onFeed()`
//     的调用以 `Collector*` 为静态型，除非整只皮被内联进调用点，否则编译器看不到 final。
//     Debug 构建下必然不内联，Release 下看内联器脸色。**那是个可能的收益，不是既有的收益。**
//   · 量级本就小：云台上行 200Hz、采集卡每帧百余包，每包两次虚派发，每秒数千次——与同一条路上
//     的 pcap 拷贝、协议解析、大端读、角度换算相比排不上号（同累加和那笔账的算法）。
// 而换来的层次是实的：**DeviceBase / Device 这一级不再认识任何官邸知识，最多认到族**。
template <HandleLike HandleT, GMBCollectorLike CollectorT, GimbalModelLike ModelT>
class GMBDevice : public Device<HandleT, GMBCollector>, public GMBDeviceBase, public ModelT
{
protected:
    using Base = Device<HandleT, GMBCollector>;
    using Base::Base; // 构造实参一路转发到 DeviceBase（statusBar + parent）

public:
    // 旁挂形制的接线：本类**是**一台 Device，故 `*this` 隐式上行即得 DeviceBase 面。
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final：管线是族级不变量，型号无权改）。本口只剩"造哪只斗"这一个决定，
    // 造完即入堆交出——份额一路只读上行，等待器与设备各持一份。
    // **公开而非私有**：它在族基上就是公开契约，拿具体官邸引用的调用点（型号专属 Dock）同样
    // 有资格调——覆写降级成私有会让访问检查按静态类型把它们挡在门外。NVI 的私有是给**可变
    // 点**留的，不是给族口留的。
    // （`setMounting` / `solve` 从前也在本层 final，**2026-09-12 一并下沉族基**：它们不依赖
    //  HandleT / CollectorT，唯一留在这儿的理由是 `mounting_` 住在这儿——把数据搬下去，那两个
    //  虚口就整对消失了。本层遂只剩"启动一只斗"这一件与模板参数真有关的事。）
    [[nodiscard]] std::shared_ptr<const GMBCollector> moveTo(const WorldModel &worldTarget) final
    {
        const auto t = solve(worldTarget);
        if (!t)
            return nullptr; // 够不着：空份额 → begin 拒收 → 整批判败（响的，不是静默）
        // 下行转型**恒真**：solve 调的是 `model()`，而本类就是那台模型，它返的必是同型号。
        return this->makeMoveCollector(static_cast<const ModelT &>(*t));
    }

    // （**`order` 已退役，2026-09-09**：它曾把一只按值传来的斗入堆成族份额。造斗口一律改返
    //  份额之后，那一步就地已经做完了——型号专有下单直接把官邸的具名造斗口交给等待器：
    //  `co_await RunAwaiter{ptz, ptz.makeCollector(meta)}`，隐式上行，中间不经任何转手。）

    // 启动：直转机制层的 start。**转型没了**（2026-09-12：机制层已只认族基）。
    // **判空必须留着**：从前那句 `dynamic_pointer_cast` 是一身兼二职——既查型又顺手挡住空份额
    // （`moveTo` 够不着时返的正是空）。如今只剩判空这一职，但它一步都不能省：解引用空份额是
    // 未定义行为，而"够不着 → 拒收 → 整批判败 → 协程报失败"这条响亮的失败路正架在它上面。
    [[nodiscard]] bool begin(const std::shared_ptr<const GMBCollector> &proto,
                             DoneFn<GMBCollector> done,
                             const std::weak_ptr<const DeviceLock> &lock) final
    {
        return proto && this->start(*proto, std::move(done), lock);
    }

    // 停机：族口直转机制层。两个基类各有一个同签名的 `stop` 虚口（族基一个、DeviceBase 一个），
    // 本定义**同时覆写两者**——于是拿族基引用和拿设备引用调到的是同一份实现。
    void stop(const std::weak_ptr<const DeviceLock> &lock) final { Base::stop(lock); }

private:
    // 可变点：照本次**作动量**造一只斗（速度等型号侧默认值就地取自家宪法）。
    // 私有虚 = NVI 可变点（派生只实现、不调用）。返具体收集器型，故必须住在模板层。
    // 注意形参是**云台作动量**不是世界角——世界换作动量那一步已由本层的 solve 做完。
    // 本层唯一的可变点。（几何那个可变点 `model()` 住族基，由下面一行就地兑现。）
    [[nodiscard]] virtual std::shared_ptr<CollectorT> makeMoveCollector(const ModelT &target) const = 0;

    // 几何可变点的兑现：**本类就是一台装配模型**，交出自己即可。
    // 写在族层而非官邸：这一行对每个型号逐字相同，官邸的义务遂降成"在基类子句里说自己是哪种
    // 云台"——`GMBDevice<PcapHandle, McztCollector, PanTiltModel>`，声明即绑定。
    [[nodiscard]] const GimbalModel &model() const final { return *this; }
};
