#pragma once
#include "Algorithm/SO3.h"                // WorldModel / GimbalModel（位姿即模型实例）
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C>
#include <algorithm>
#include <chrono>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <QList>
#include <QByteArray>
#include <QDateTime>
#include <vector>
#include "Device/GMBCollector.h"          // 本族收集器契约 + GMBCollectorLike 钉扣
#include "Device/DeviceBase/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike
#include "GMBAngleChart.h"                 // 角度时间窗图 + 实时角度读数（族层持有 / 族层做分区）
#include <QFormLayout>
#include <QPushButton>
#include "AppConfig.h"                     // 安装标定输入框的默认值与范围
#include "Device/DeviceBase/CollapsibleSection.h" // 设备页右栏分区
#include "Params/ParamForLineEdit.h"        // 安装标定输入框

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
//     GMBDevice<HandleT, CollectorT> : Device<H,族斗>, GMBDeviceBase  ← 在此汇合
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
//      · setMounting —— 安装标定。**验锁**，故是虚口（锁谓词住 DeviceBase，族基够不着）。
//      · worldOf —— moveTo 的**逆**：到位斗 → 它实际指向的世界朝向。
//      · sortTargets —— 给一批已下好单的斗算出行进顺序（交回下标，不动名单）。**静态**：排序依据全在斗身上
//        （`commanded()`），本口一个字都不读 this；写在这儿是因为这条规矩是族级的。
//
// **几何换算住本类**（2026-09-15 用户：下放到族基，层次更准）：`mounting_` 私有持有，`gimbalOf`（反解）/
// `worldOf`（正向）/ `setMounting` 都是非虚的族级实现——它们不碰 HandleT / CollectorT。setMounting 要验锁，
// 而锁谓词是 DeviceBase 的 protected、旁挂的族基够不着，故只留一个私有纯虚 `canWriteMounting` 交模板层兑现。
// （2026-09-13 曾反过来把数据下沉到模板层、本类回纯接口，理由正是验锁；NVI 一问即解，数据回到族级。）
//
// **几何已整个离开本类**（2026-09-12，三步走完）：`solve` 先从公开族口降到私有、再下沉到族
// 模板层、最后连名字都没了（内联进 `moveTo`）；`model()` 那道转发皮随之零客户，一并删除。
// 每一步的推手都一样——**它的客户一个个找到了更直的路**：建表方改拿斗自报的 `commanded()`，
// 于是排序不再需要换算；而换算的唯一剩余用户 `moveTo` 住在族模板层，直呼静态的
// `PanTiltModel::fromOrientation` 即得，也就不需要谁替它转发。
// 本类如今只保管"这台架在哪"这一件事实。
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
    //
    // **验锁（lockMatches：空闲，或出示的正是持有者的令牌）**，返"写没写进去"（2026-09-13）。
    // **从前不验是因为不必**：安装标定只在 moveTo 造斗那一刻读一次，斗里记的已是云台角，事后
    // 改它伤不到已经造好的斗。**worldOf 一立，同一束要读它两次**——去程（造斗）与回程（交付
    // 时换回世界朝向）。两次之间若被人改掉，去程回程用的是两份标定，风廓线里混进一束错参考系
    // 的数据，而且不响。
    // 空令牌 = "我不持锁"：云台空闲时照样写得进（没有 run 依赖它），有人持锁时一律拒。
    [[nodiscard]] bool setMounting(const WorldModel &zeroPose, const std::weak_ptr<const DeviceLock> &lock)
    {
        if (!canWriteMounting(lock))
            return false; // 有人持锁、且不是出示者：此刻有 run 依赖这份标定
        mounting_ = zeroPose;
        return true;
    }

    // ── moveTo 的逆：到位斗 → 它**实际**指向的世界朝向 ───────────────────────────
    // 调用面：编排层拿到位斗，换成世界朝向再交给采集卡的 consume——采集卡从此不认识云台斗。
    // **读实测不读命令**（`measured()` 而非 `commanded()`）：风廓线要的是这一束真实指向哪儿，
    // 到位判定容许的那点偏差也算进去。
    // **空 = 答不出**：空份额、斗还没收到过上报，或实测出了正向定义域（俯仰越过 ±180°，实机不会发生）。
    // 实测俯仰越过 90°（MCZT 协议上沿 92°）**照样换得出**：越过 ±90° 只用于正向，这里正是正向（2026-09-15 用户裁定）。
    // 后者只在目标贴着天顶时发生（2026-09-15 图册放宽到全球后，俯仰抖到负值不再出图册），而那种几何（俯仰≈90 即近天顶，四束同向）
    // 本来就反演不出三维风——`WindProfile::Calc` 见到空朝向也会整组拒绝，是响的。
    // **不验锁**：只读；它读到的标定之所以可信，是 setMounting 那一侧验锁保证的。
    // **本口是份额的使用端**：判空归这里（代客解引用禁令）。
    [[nodiscard]] std::optional<WorldModel> worldOf(const std::shared_ptr<const GMBCollector> &settled) const
    {
        if (!settled)
            return std::nullopt;
        const auto pose = settled->measured();
        if (!pose)
            return std::nullopt; // 还没收到过上报，或实测出了正向定义域
        return worldOf(*pose);
    }

    // 正向本体：云台位形 → 世界朝向，R_世界 = R_安装 · R_云台。回程的翻滚是**被钉死的那个值**（双轴没有第三个
    // 自由度），WorldModel 如实带着它；风廓线只读方位与高度，不受影响。角度图的实时世界角也走这里。
    [[nodiscard]] std::optional<WorldModel> worldOf(const PanTiltModel &pose) const
    {
        return WorldModel::fromOrientation(mounting_.toOrientation() * pose.toOrientation());
    }

    // ── 给一批已下好单的斗算出**行进顺序** ──────────────────────────────────────
    // **交回下标顺序，不交回排好的名单**（2026-09-13 用户裁定）：`order[k]` = 行进顺序里第 k 站是原名单的
    // 第几只（例：水平角 [25, 170, 47, 66] → 顺序 [0, 2, 3, 1]）。本口不动名单——建表方可能还有别的东西
    // 要按同一顺序走（比如与每束关联的采集卡斗），顺序交出去，谁要用谁照着取：`排好的[k] = 原[order[k]]`，
    // 或者干脆不重排，直接 `for (i : order)` 遍历。
    // **为什么交顺序而不交名次**（名次 = "原第 i 只排第几"，同例是 [0, 3, 1, 2]）：顺序是排序直接产出的，
    // 不必再求一次逆；使用端按它取值，几只关联名单都一样地 push_back，也能不重排直接遍历。名次要按
    // 名次写回，得先把目标名单撑到全长。两者互为逆排列，UI 无感。
    // 并列时按原先后（稳定排序），顺序恒是 0..n−1 的一个排列。
    // **静态**：它一个字都不读 `this`——排序依据全在斗身上。写在本类里是因为这条规矩是**族级**
    // 的（"云台该按什么顺序走"），不是某一台设备的属性。
    //
    // **排序键取斗的 `commanded()` 水平角**，即云台系里转圈那根轴。
    // **为什么不按世界方位角排**：本云台无滑环，要紧的是那道**切口**落在哪。安装只要绕方位
    // 转一下，世界角与云台角的环序虽同、相位却被挪走了；安装再带上俯仰或翻滚，那个映射连单调
    // 都不是。故排序键必须是云台系的——而**斗自己就说得出**，不必再向设备要一次换算（本口因此
    // 既不需要安装标定也不需要装配模型，那两样正是 2026-09-12 得以把 `solve` 赶下模板层、把
    // `model()` 整口删掉的原因）。
    // 直接读 `pan()`：本族只有双轴 pan-tilt 云台（2026-09-13 写死，理由见 GMBDevice 类注），
    // 从前绕"第一根轴就是转圈那根"去泛指任意云台，是在替一台还没遇到的设备说话。
    //
    // **空 = 名单里有排不了的**：空份额（`moveTo` 够不着时返的正是空），或斗没有单一目标
    // （扇扫 / 循环 / 方向键连动——那几档谈不上"先去哪后去哪"）。整批作废，**而且是在任何
    // 东西动起来之前**：这正是建表这一步存在的主要理由。
    [[nodiscard]] static std::optional<QList<qsizetype>>
    sortTargets(const QList<std::shared_ptr<const GMBCollector>> &collectors)
    {
        QList<std::pair<double, qsizetype>> keyed; // (排序键, 原下标)
        keyed.reserve(collectors.size());
        for (qsizetype i = 0; i < collectors.size(); ++i)
        {
            const auto &c = collectors[i];
            if (!c)
                return std::nullopt; // 空份额 = 那一束够不着
            const auto target = c->commanded();
            if (!target)
                return std::nullopt; // 没有单一目标：排不了
            keyed.emplace_back(target->pan(), i);
        }
        std::stable_sort(keyed.begin(), keyed.end(),
                         [](const auto &a, const auto &b) { return a.first < b.first; });

        QList<qsizetype> order;
        order.reserve(keyed.size());
        for (const auto &k : keyed)
            order.push_back(k.second);
        return order;
    }

    // 下单：把"指向世界的这个方向"造成一只斗交出来。
    // 下单：把"指向世界的这个方向"造成一只斗交出来。
    // 调用面 `co_await RunAwaiter{gmb, gmb.moveTo(world)}`。
    // **收的是世界角，不是作动量**（2026-09-11 改）：换算连同安装标定一并归本族，调用方遂不必
    // 认识 GimbalModel，也不必知道这台云台架得正不正。
    // **够不着就返空份额**：`begin` 随即拒收 → 等待器整批判败 → 协程报失败，是响的。
    // 建表方要**在东西动起来之前**就知道，把这批份额交给 `sortTargets`——空份额在那里当场作废。
    // 非 const：造斗要读官邸的可变出生属性（如型号侧默认速度），且下单本就不是只读动作。
    // 返族基份额而非具体型：族基是非模板的，具体型在此必须擦掉——**擦到族基为止**，编排层的
    // 账本遂族级有型（等待器直接交回一支 `shared_ptr<const GMBCollector>` 的名单）。
    [[nodiscard]] virtual std::shared_ptr<const GMBCollector> moveTo(const WorldModel &worldTarget) = 0;

    // 世界角 → 云台位形（反解）：R_云台 = R_安装⁻¹ · R_世界(目标)，再由 `PanTiltModel::fromOrientation` 解出。
    // `worldOf` 的去程，只是**不造斗**。结果恒在反解值域内（水平 [0,360)、俯仰 [−90°,90°]）。
    // **不查本台行程**：行程是型号的事，官邸造斗 / 组包时验这个结果在不在自己的范围内。
    // 2026-09-15 从 moveTo 里拆出（用户：云台控制不需要结果，直接发指令即可），同日**下放到族基**（用户：层次更准
    // ——它不碰 HandleT / CollectorT，只读安装标定，而标定是族级事实）。
    [[nodiscard]] std::optional<PanTiltModel> gimbalOf(const WorldModel &worldTarget) const
    {
        return PanTiltModel::fromOrientation(mounting_.toOrientation().inverse() * worldTarget.toOrientation());
    }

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
    GMBDeviceBase() = default;
    // **非虚 + protected**：本类从不拥有对象，编排层只借指针（设备本体归装配根值持有）。
    // protected 封死 `delete (GMBDeviceBase *)p`，非虚遂安全——同 Collector 的判例。
    ~GMBDeviceBase() = default;

private:
    // 安装标定写口的验锁（NVI 可变点，族模板层一行兑现）：锁谓词 `lockMatches` 是 DeviceBase 的 protected，
    // 族基旁挂在链外够不着——数据住本类，只把"锁对不对"这一问交给链上的派生。
    [[nodiscard]] virtual bool canWriteMounting(const std::weak_ptr<const DeviceLock> &lock) const = 0;

    // 安装标定：这台云台架在哪（世界系作动量；出生态 = 水平正北）。读写全在主线程，无需同步。
    WorldModel mounting_;
};

// ── GMBDevice<HandleT, CollectorT>：云台族的**实现层**（模板 = 族级样板写一次）。
//    **QObject 那条基必须写在前面**（Qt 规矩），族接口旁挂在后。
//    族口在此一律 final：`device` / `moveTo` / `worldOf` / `setMounting` / `begin` / `stop`，以及常态灶
//    `onStream`（画角度图、交回喂斗字节）。这些是**族级管线与机制层词汇，官邸本不该认识**。
//    官邸只剩两个可变点：`makeMoveCollector`（给我一只斗）与 `decodeStream`（把一口上行解开）；
//    设备页另有两个：`makeConnectionSection` / `makeControlSection`（2026-09-14）。
// **机制层只认族基**（2026-09-12）：`Device<HandleT, GMBCollector>`，不再是具体收集器型。
// 换来的是 `begin` 里那次 `dynamic_pointer_cast` 整口消失；付出的是热路径（`feed`）上的虚派发
// 不再有被去虚化的可能。这笔账划算，理由有二：
//   · **去虚化本来就未必发生**——`Collector::feed` 是非虚皮，它体内对 `settled()` / `onFeed()`
//     的调用以 `Collector*` 为静态型，除非整只皮被内联进调用点，否则编译器看不到 final。
//     Debug 构建下必然不内联，Release 下看内联器脸色。**那是个可能的收益，不是既有的收益。**
//   · 量级本就小：云台上行 200Hz、采集卡每帧百余包，每包两次虚派发，每秒数千次——与同一条路上
//     的 pcap 拷贝、协议解析、大端读、角度换算相比排不上号（同累加和那笔账的算法）。
// 而换来的层次是实的：**DeviceBase / Device 这一级不再认识任何官邸知识，最多认到族**。
//
// **装配模型写死 `PanTiltModel`**（2026-09-13 用户裁定，删掉 `ModelT` 模板口与它的钉扣）：
// 那个口是在为"下一台可能不是 pan-tilt"的云台预留，而下一台还没遇到。**没遇到就不知道抽象里
// 哪些是缺的、哪些是多余的**——MCZT 就是前车之鉴：协议分层自以为干净，接上网口云台才发现要
// 另立族与换耦层才真正解开。拿一台虚拟设备去试这个抽象也不划算：试完删掉，留下的抽象反而
// 没人看得懂。所以现在不猜：功能不留多余，缺的等真遇到了再加。
// 连带退场的残余：`GimbalModelLike`、`GimbalModel::fromActuation`，以及斗上"按轴序对位的
// 一袋 double"（`measured()` / `commanded()` 改交 `optional<PanTiltModel>`）。
// **`GimbalModel` 基类不在此列**：它有两个真实的具体子类（世界系三轴、云台双轴），轴数不同，
// PoE 通用正向与关节表是被这两个现有客户用着的共享实现，不是预留。
// **也不再继承 `PanTiltModel`**（同日稍后，用户指出）：写死之后，继承来的那台模型只剩一个写者
// （常态灶把实测角摆进去）、零读者——回显要的是那一对数，反解用静态口，回程用斗交回的位形。
// 一台没人读的位姿，还带着"工作线程写、读口公开挂在设备上"的同步隐患，遂随继承一并删除。
template <HandleLike HandleT, GMBCollectorLike CollectorT>
class GMBDevice : public Device<HandleT, GMBCollector>, public GMBDeviceBase
{
protected:
    using Base = Device<HandleT, GMBCollector>;
    using Base::Base; // 构造实参一路转发到 DeviceBase（parent）

public:
    // 旁挂形制的接线：本类**是**一台 Device，故 `*this` 隐式上行即得 DeviceBase 面。
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final：管线是族级不变量，型号无权改）。本口只剩"造哪只斗"这一个决定，
    // 造完即入堆交出——份额一路只读上行，等待器与设备各持一份。
    // **公开而非私有**：它在族基上就是公开契约，拿具体官邸引用的调用点（型号专属 Dock）同样
    // 有资格调——覆写降级成私有会让访问检查按静态类型把它们挡在门外。NVI 的私有是给**可变
    // 点**留的，不是给族口留的。
    //
    // **世界目标的第三个分量（翻滚）给多少都一样**：指向是 S² 上的一点、朝向是 SO(3) 上的一
    // 点，同一指向的全部朝向构成陪集 R·SO(2)，而 SO(3)/SO(2) ≅ S²——翻滚正是那根纤维的坐标。
    // `intrinsicXYZ` 提取的前两个角只读 E 的第三列，而内旋 XYZ 乘积的第三列与第三个角无关，
    // 故算出来的 {pan, tilt} 对目标翻滚恒不敏感（零安装与三组倾斜安装均已数值核过）。
    // 反过来**云台自己的翻滚不是自由量而是被钉死的**：双轴只有两个自由度，指向用掉两个就没得
    // 剩——基座水平时它恒为 0，基座一歪它就成了 pan/tilt 的一个确定函数，且无法选择。
    // 对一束激光无所谓（光没有翻滚）；换成有朝向的载荷（相机像旋、偏振轴）这一条就要命。
    // ── 换算在 gimbalOf 里（下方紧邻），本口只把结果交给造斗 ─────────────────────
    //     R_云台 = R_安装⁻¹ · R_世界(目标)，再由本台的装配模型反解。
    // **世界系本身也是一台云台**（三正交轴虚拟云台）：安装标定与世界目标都是它的作动量，
    // 故两者都经同一个 `toOrientation` 变成朝向，减法就是一次矩阵乘。
    // **真逆运动学不在这儿**：它住各模型自己的静态 `fromOrientation`，gimbalOf 只做"减去安装
    // 姿态"那一步。反解直呼 `PanTiltModel::fromOrientation(...)`，得到的就是**具体型**的位姿
    // ——没有下行转型，也没有一次堆分配。
    // （这三行一度是一个具名的 `solve`，2026-09-12 连同它一并删掉：唯一的用户就是本口，
    //  而一层只有一个用户的薄转发不如摊开——两轮之前它还是公开族口，两轮之内降到私有、
    //  再降到不存在，每一步都是因为它的客户一个个找到了更直的路。
    //  2026-09-15 又拆回一口 `gimbalOf`：第二个用户出现了——设备页的"前往世界角"只要一帧命令、不要斗。）
    [[nodiscard]] std::shared_ptr<const GMBCollector> moveTo(const WorldModel &worldTarget) final
    {
        // **原物递交，不代客解引用**（本仓铁律）：算出来的是一格 optional，就把那一格整个交
        // 下去。判空是**造斗方**的事——空位形只有一种造法（造不出来），那句话该由它自己说。
        return this->makeMoveCollector(gimbalOf(worldTarget));
    }

private:
    // 安装标定写口的验锁：锁谓词是机制层的 protected，本层是它的派生，够得着（数据与写口在族基）。
    [[nodiscard]] bool canWriteMounting(const std::weak_ptr<const DeviceLock> &lock) const final
    {
        return this->lockMatches(lock);
    }

public:

    // （**`order` 已退役，2026-09-09**：它曾把一只按值传来的斗入堆成族份额。造斗口一律改返
    //  份额之后，那一步就地已经做完了——型号专有下单直接把官邸的具名造斗口交给等待器：
    //  `co_await RunAwaiter{ptz, ptz.makeCollector(meta)}`，隐式上行，中间不经任何转手。）

    // 启动：份额原物直转机制层的 start。本口如今**一个字的活都没干**，只把族级词汇原样递进去
    // ——转型随"机制层只认族基"消失，判空随"start 收份额"回到了原语体内（本仓铁律：传递端零
    // 代劳，判空 / 解引用全归使用端）。留着它是因为它是**协议转换的落点**：机制层的启动口按
    // `Device` 的模板实参说话，编排层只认族基，两套词汇之间要有一道翻译——哪天两边再分岔，
    // 翻译还得写在这儿。
    [[nodiscard]] bool begin(const std::shared_ptr<const GMBCollector> &proto,
                             DoneFn<GMBCollector> done,
                             const std::weak_ptr<const DeviceLock> &lock) final
    {
        return this->start(proto, std::move(done), lock);
    }

    // 停机：族口直转机制层。两个基类各有一个同签名的 `stop` 虚口（族基一个、DeviceBase 一个），
    // 本定义**同时覆写两者**——于是拿族基引用和拿设备引用调到的是同一份实现。
    void stop(const std::weak_ptr<const DeviceLock> &lock) final { Base::stop(lock); }

    // ── 设备页：DeviceBase 的两口在本族落地（final）────────────────────────────────
    // 图表：本族只有一张角度时间窗（**住族层**——两台云台交出的回显形状一样，放这里都自动有图）。
    [[nodiscard]] QList<QWidget *> charts() final { return {&angleChart_}; }

    // 分区：**本族三块**——设备连接（官邸做）、状态展示（本层做：实时角度，取自角度图那条通路）、
    // 设备控制（官邸做，本层在末尾补"安装标定"——setMounting 是族口，两台云台一字不差）。
    [[nodiscard]] QList<CollapsibleSection *> makeSections() final
    {
        auto *connection = makeConnectionSection();

        auto *status = new CollapsibleSection(QStringLiteral("状态展示"));
        status->addWidget(new AngleReadoutCard(angleChart_));

        auto *control = makeControlSection();
        control->addSubtitle(QStringLiteral("安装标定"));
        auto *form = new QFormLayout;
        form->addRow(mountAzimuth_.label(), mountAzimuth_.edit());
        form->addRow(mountElevation_.label(), mountElevation_.edit());
        form->addRow(mountRoll_.label(), mountRoll_.edit());
        auto *apply = new QPushButton(QStringLiteral("设定标定"));
        form->addRow(apply);
        control->addLayout(form);
        // PMF，receiver = 本设备：按钮先亡（设备页先析构）则连接随之断开。
        QObject::connect(apply, &QPushButton::clicked, this, &GMBDevice::applyMounting);

        return {connection, status, control};
    }

private:

    // ── 常态灶：本层接管（2026-09-13 用户裁定）──────────────────────────────────
    // [worker] 模板层 `onStream` 的族级落地，**final**：每一口上行都过，有没有 run 都照跑。
    // 型号只做一件事：`decodeStream` 把字节解一遍，交回**两样**——
    //   · 标准实测角 `{pan, tilt}`：本层拿去画角度图（设备页的实时角度也取自那条通路）；
    //   · 喂斗的**个性化数据**（字节）：本层原样上交机制层，由它喂给当前的斗。
    // **一帧只解一次**（同日第二版）：从前常态灶与斗各解同一帧；如今斗收到的是型号自己打好的
    // 中间形态，只做简单解析。
    //
    // （同日曾把实测角写进继承来的 PanTiltModel 当"实时位形"；零读者，随继承一并删除。）
    // **final 的代价**：官邸不再能覆写常态灶。MCZT 的 BIT 状态字要上报，得另开型号可变点。
    [[nodiscard]] QByteArray onStream(const QByteArray &raw) final
    {
        auto [act, fed] = decodeStream(raw);
        // **绘图抽稀在投递之前**（2026-09-14 用户裁定）：距上次投递不足 kPlotInterval 的一口不投——MCZT 回显 200Hz，
        // 从前每口都投回主线程换算世界角、再由图丢掉绝大部分。喂斗不受影响。
        // 间隔用单调时钟判（系统时间回拨不会让图停更），时间戳仍取墙钟（DateTime 轴口径）。
        if (act.size() >= 2)
        {
            const auto now = std::chrono::steady_clock::now();
            if (now - lastPlotAt_ >= kPlotInterval)
            {
                lastPlotAt_ = now;
                // 时间戳盖在收到这一口的工作线程上（排队到主线程会晚）；世界角换算要读 mounting_ [主]，故投回主线程再算。
                // 上下文对象 = 本设备（QObject）：设备先亡则排队中的调用随之作废，捕获裸 this 由此成立（receiver = 自身）。
                const double tSec = QDateTime::currentMSecsSinceEpoch() / 1000.0;
                QMetaObject::invokeMethod(
                    this, [this, tSec, pan = act[0], tilt = act[1]] { plotAngles(tSec, pan, tilt); },
                    Qt::QueuedConnection);
            }
        }
        return std::move(fed); // 视图原样上交：移动不碰字节
    }

    // [worker] **型号该填**：一口上行 → { 实测角 `{pan, tilt}`（°，云台系），喂斗的字节 }。
    //   · 实测角**空** = 这一口没有可交的角度（不是角度上报 / 校验不过 / 两轴还没凑齐）；
    //   · 字节**空** = 这一口没有给斗的东西。两样的就绪时机可以不同（sqaf 要攒够"上一次"才喂斗）。
    // **字节用 `QByteArray::fromRawData` 指向官邸自己的成员缓冲**，不拷：机制层在同一次同步派发
    // 里就喂给斗，斗当场取值、不存这只 QByteArray；下一口才覆写缓冲。字节布局是官邸与自家斗之间
    // 的约定，住型号夹，本层不认识。
    // **非 const**：型号要写自己的缓冲，有的还要攒另一根轴（sqaf 的 Pelco 应答经、纬分帧）。
    // **不是纯虚**（更正同日上一版的纯虚）：本口在工作线程上被 onStream 调用，而 Handle 最后才停
    // ——本层析构期间动态类型已退回本层，纯虚即 purecall（判例"析构兜底路径上的虚函数不得纯虚"）。
    // 默认交空：不写、不喂。代价明码：官邸漏写不再编不过，只会静默无回显、斗永不判齐。
    [[nodiscard]] virtual std::pair<std::vector<double>, QByteArray> decodeStream(const QByteArray &)
    {
        return {};
    }

    // 本层另一个可变点：照本次**位形**造一只斗（速度等型号侧默认值就地取自家宪法）。
    // 私有虚 = NVI 可变点（派生只实现、不调用）。返具体收集器型，故必须住在模板层。
    // 注意形参是**云台位形**不是世界朝向——换算那一步已在 moveTo 里做完。
    //
    // **形参带着 optional 那一格**（2026-09-12，本仓铁律"代客解引用害人害己"）：空 = 够不着，
    // 此时**返空份额**——而后 `begin` 拒收 → 等待器整批判败 → 协程报失败，是响的。
    // 代价如实记：这一句守卫每台官邸各写一遍，而它表达的是**族级**不变量。换来的是调用点没有
    // `*`——传递端不替使用端做判空与解引用，那是禁令的原话。
    [[nodiscard]] virtual std::shared_ptr<CollectorT>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const = 0;

    // [主] 设备页的两个可变点（官邸填）：设备连接、设备控制两块分区，**现做现交**（交出即归设备页）。
    // 状态展示与安装标定是族级的，本层自己做（见 makeSections）。
    [[nodiscard]] virtual CollapsibleSection *makeConnectionSection() = 0;
    [[nodiscard]] virtual CollapsibleSection *makeControlSection() = 0;

    // [主] "设定标定"：三个输入框构造 WorldModel → setMounting。空令牌 = 空闲时过、被任务占用时拒（验锁见 setMounting）。
    void applyMounting()
    {
        const auto pose = WorldModel::at(mountAzimuth_.value(), mountElevation_.value(), mountRoll_.value());
        if (!pose)
        {
            this->log().post(QStringLiteral("标定角不在世界系定义域内，未写入"));
            return;
        }
        if (!setMounting(*pose, {}))
        {
            this->log().post(QStringLiteral("设备正被占用，安装标定未写入"));
            return;
        }
        this->log().post(QString("安装标定已设定：方位 %1°，高度 %2°，横滚 %3°")
                             .arg(mountAzimuth_.value(), 0, 'f', 2)
                             .arg(mountElevation_.value(), 0, 'f', 2)
                             .arg(mountRoll_.value(), 0, 'f', 2));
    }

    // [主] 一个回显采样（已在投递前抽稀）→ 换算世界角 → 交图。
    // 世界角走族基 worldOf（正向）；实测角出了正向定义域（at 不收）则记 NaN，曲线断开。俯仰越过 90° 照常换算。
    void plotAngles(const double tSec, const double pan, const double tilt)
    {
        constexpr double nan = std::numeric_limits<double>::quiet_NaN();
        const auto pose = PanTiltModel::at(pan, tilt);
        const auto world = pose ? this->worldOf(*pose) : std::optional<WorldModel>{};
        angleChart_.append(tSec, pan, tilt, world ? world->azimuth() : nan, world ? world->elevation() : nan);
    }

    // [主] 角度时间窗图（值持有，无 parent；设备页挂上时借走、析构时摘还）。重画耗时统计记进本台日志。
    GMBAngleChart angleChart_{this->log().poster()};

    // [主] 安装标定的三个输入框（原 MountingCard 类，2026-09-14 并入本层：两台云台共用、只接族口）。
    // 值由本层保管；控件做进分区后归设备页（参数对象里是 QPointer，控件先亡自动变空）。
    DoubleParamForLineEdit mountAzimuth_{QStringLiteral("零位方位角（°）"), AppConfig::SiteCalib::zeroAzimuth,
                                         AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
                                         this->log().poster()};
    DoubleParamForLineEdit mountElevation_{QStringLiteral("零位高度角（°）"), AppConfig::SiteCalib::zeroElevation,
                                           AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
                                           this->log().poster()};
    DoubleParamForLineEdit mountRoll_{QStringLiteral("零位横滚角（°）"), AppConfig::SiteCalib::zeroRoll,
                                      AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax,
                                      this->log().poster()};

    // [worker] 绘图抽稀：上一次投递的单调时刻（仅常态灶读写；出生为时钟纪元，首口必过）。
    static constexpr std::chrono::milliseconds kPlotInterval{500};
    std::chrono::steady_clock::time_point lastPlotAt_{};
};
