#pragma once
#include <mutex>
#include <chrono>
#include "Algorithm/SO3.h"                // WorldModel / GimbalModel（位姿即模型实例）
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C>
#include <algorithm>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <QList>
#include <QByteArray>
#include <QDateTime>
#include <QElapsedTimer>
#include <vector>
#include "Device/GMBCollector.h"          // 族级具体收集器（喂位形、判静止且到位）
#include "Device/DeviceBase/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike
#include "GMBAngleChart.h"                 // 角度时间窗图 + 实时角度读数（族层持有 / 族层做分区）
#include "AppConfig.h"                     // 安装标定输入框的默认值与范围
#include <QQuickItem>                                // 图表 item 的 QML 面（chartItems）
#include <QUrl>
#include "Params/ParamForLineEdit.h"

// ============================================================
// GMBDevice.h — **云台族**的两层：纯接口族基 GMBDeviceBase（编排层拿的就是它）+ 模板族层
// GMBDevice<HandleT>（族级实现写一次）。
//
// **为什么要有族，以及族分在哪**：编排层要能对"任意型号、任意台数"的云台下单，那就得有一个
// 能同时指向 SqafDevice 与 McztDevice 的指针 —— 即类型擦除，即非模板基类。而"是云台还是采集
// 卡"这件事编排层**必须**知道（任务的形状就是"一台云台配一台卡"），"是哪个型号"则**不该**
// 知道（知道了就被型号污染，加一个型号就要改编排层）。族基正落在这两句话之间。
//
// **族是旁挂的，不串在设备链上**（2026-09-06 用户定案）：
//     GMBDeviceBase（不继承任何东西）
//     Device<HandleT, GMBCollector> : DeviceBase : QObject      ← 机制链，一个字不动
//     GMBDevice<HandleT> : Device<H, GMBCollector>, GMBDeviceBase  ← 在此汇合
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
//        要加锁（锁请求收 DeviceBase&）、要停机（等待器撤单调 DeviceBase 的虚口），而族基
//        不在那条链上，只能由实现方把 this 交出来。
//      · collectorFor —— **下单 = 照一个云台位形交出一只斗**（数据，不是行为）；越出本台行程由官邸拒收（空份额）。编排层把它连同本族基一起交给
//        `RunAwaiter<GMBDeviceBase>`。
//      · begin  —— 启动那只斗。等待器在挂起成立后调它一次；返"设备收不收"。
//        （2026-09-09：这两口从前是一口 `collectorFor -> StartFn`，返的是一支擦除闭包。等待器改按族
//        模板化后族基本身就是可存的类型，闭包遂无处可用，单据由行为变回数据。）
//      · setMounting —— 安装标定。**验锁**，故是虚口（锁谓词住 DeviceBase，族基够不着）。
//      · gimbalOf / worldOf —— 世界朝向 ⇄ 云台位形（含安装标定），一去一回，**两边都只认位形**。
//      （`sortTargets` 于 2026-09-16 删除：它按水平角排序，等于族基替官邸假定位形不越过 ±90°——族基不碰角度数值。
//       行进顺序改由人工在任务页排；将来要自动排，归官邸。）
//
// **几何换算住本类**（2026-09-15 用户：下放到族基，层次更准）：`mounting_` 私有持有，`gimbalOf`（反解）/
// `worldOf`（正向）/ `setMounting` 都是非虚的族级实现——它们不碰 HandleT。setMounting 要验锁，
// 而锁谓词是 DeviceBase 的 protected、旁挂的族基够不着，故只留一个私有纯虚 `canWriteMounting` 交模板层兑现。
// （2026-09-13 曾反过来把数据下沉到模板层、本类回纯接口，理由正是验锁；NVI 一问即解，数据回到族级。）
//
// **收集器是收集器，位形是位形**（2026-09-15 用户）：族口里不再有"收斗、在里面取位形"的混合口——原先的
// `worldOf(到位斗)` 已删、`collectorFor` 收位形。从斗取位形（`measured()` / `target()`）是调用方的事；
// 世界角 → 位形（gimbalOf）→ 造斗（collectorFor，官邸查行程）各是一步。
// **族基不碰角度数值**（2026-09-16 用户）：本类只经手 `WorldModel` / `PanTiltModel` 两个类型，不读其中任何一个 double。
class GMBDeviceBase
{
public:
    // 本族的收集器基（`RunAwaiter<GMBDeviceBase>` 由此取账本的元素型——族基是非模板类，
    // 故这条别名就是等待器"存得下"的全部依据）。
    using CollectorBase = GMBCollector;

    // 交出 DeviceBase 面（族模板层一行实现：`return *this;` 走隐式上行）。
    [[nodiscard]] virtual DeviceBase &device() noexcept = 0;

    // ── 这台云台的方位轴上有没有滑环（2026-09-21 用户提：铭辰有、视强没有）───────────────
    // **是族级特性，不是型号知识的泄漏**：每台云台都答得上（族级验收条件"无一字段是某成员填不出的"），
    // 而答案由官邸按自己的机械事实给。
    // 有滑环 = 方位可一直同向转，跨 360° 不必回绕；没有 = 线缆会绞，越过零点只能沿原路退回来。
    // **只影响编排与显示，不影响下发**：下发的是绝对位形，走哪条路是云台自己的事。今天的唯一读者是
    // 任务页（轮末那一笔怎么画、提示词怎么写）；将来自动排行进顺序也得看它。
    [[nodiscard]] virtual bool hasSlipRing() const noexcept = 0;

    // ── 安装标定：这台云台架在什么斜面上 ───────────────────────────────────────────
    // **它是设备的属性，不是任务的参数**（2026-09-11 从编排层搬来）：云台架好就不动，直到重新
    // 架设；而从前它每次采集都由 UI 经 RunPlan 递一遍，是"per-device 的事实当 per-run 参数传"。
    // 形参是**世界系作动量**（三正交轴虚拟云台的 {方位, 高度, 翻滚}），即基座零位的朝向。
    // **这三个数都当真**：基座的翻滚是实打实的物理，歪着架就会让同一组 pan/tilt 指到别处去。
    // 出生态是水平正北架设（全零），故没标定过也跑得动——只是世界系与云台系重合。
    //
    // **验锁（lockMatches：空闲，或出示的正是持有者的令牌）**，返"写没写进去"（2026-09-13）。
    // **从前不验是因为不必**：安装标定只在 collectorFor 造斗那一刻读一次，斗里记的已是云台角，事后
    // 改它伤不到已经造好的斗。**worldOf 一立，同一束要读它两次**——去程（造斗）与回程（交付
    // 时换回世界朝向）。两次之间若被人改掉，去程回程用的是两份标定，风廓线里混进一束错参考系
    // 的数据，而且不响。
    // 空令牌 = "我不持锁"：云台空闲时照样写得进（没有 run 依赖它），有人持锁时一律拒。
    [[nodiscard]] bool setMounting(const WorldModel &zeroPose, const std::shared_ptr<const DeviceLock> &lock)
    {
        if (!canWriteMounting(lock))
            return false; // 有人持锁、且不是出示者：此刻有 run 依赖这份标定
        mounting_ = zeroPose;
        return true;
    }

    // ── 正向：云台位形 → 世界朝向，R_世界 = R_安装 · R_云台 ─────────────────────────
    // 与 gimbalOf 一去一回，**两边都只认位形**。原先另有一个 `worldOf(到位斗)`，把"从斗取实测位形"与"位形换世界"
    // 揉成一口（2026-09-15 用户：收集器与位形是两样东西），已删——编排层先 `measured()` 取实测位形，再调本口。
    // 回程的翻滚是**被钉死的那个值**（双轴没有第三个自由度），WorldModel 如实带着它；风廓线只读方位与高度。
    // 实测俯仰越过 90°（如 MCZT 协议上沿 92°）照样换得出——那是位形环面的另一半。
    // **不验锁**：只读；它读到的标定之所以可信，是 setMounting 那一侧验锁保证的。角度图的实时世界角也走这里。
    [[nodiscard]] std::optional<WorldModel> worldOf(const PanTiltModel &pose) const
    {
        return WorldModel::fromOrientation(mounting_.toOrientation() * pose.toOrientation());
    }

    // 造斗：照一个**云台位形**造一只斗交出来——位形 → 收集器（2026-09-16 由 collectorFor 改名：它不让云台动，只造斗）。
    // 调用面 `co_await RunAwaiter{lock, gmb, gmb.collectorFor(位形)}`。反方向（收集器 → 位形）是收集器自己的读口
    // `target()`（命令位形）/ `measured()`（实测位形）——转换所需的信息全在斗里，不在设备上另开一口。
    // **收位形**（2026-09-15 由收世界角改）：世界角 → 位形归族基 gimbalOf，调用方先换，再造斗。
    // **越出本台行程就返空份额**：官邸造斗（makeMoveCollector）时查，`begin` 随即拒收 → 等待器整批判败 → 协程报失败，是响的。
    // 建表方要**在东西动起来之前**就知道：逐个造斗，任一为空即计划无效。
    // **形参带着 optional 那一格**（本仓铁律"代客解引用"）：gimbalOf 交出的就是一格 optional，原样递下去，空 = 解不出。
    // 非 const：造斗要读官邸的可变出生属性（如型号侧默认速度），且下单本就不是只读动作。
    // 返族基份额而非具体型：族基是非模板的，具体型在此必须擦掉——**擦到族基为止**，编排层的
    // 账本遂族级有型（等待器直接交回一支 `shared_ptr<const GMBCollector>` 的名单）。
    [[nodiscard]] virtual std::shared_ptr<const GMBCollector> collectorFor(const std::optional<PanTiltModel> &target) = 0;

    // 世界角 → 云台位形（反解）：R_云台 = R_安装⁻¹ · R_世界(目标)，再由 `PanTiltModel::fromOrientation` 解出。
    // `worldOf` 的去程，只是**不造斗**。交出的是位形（水平 [0,360)、俯仰 (−180°,180°]），按剩余翻滚选支。
    // **不查本台行程**：行程是型号的事，官邸造斗 / 组包时验这个位形在不在自己的范围内（"小解耦"：两边不互抄数）。
    // 2026-09-15 从 collectorFor 里拆出（用户：云台控制不需要结果，直接发指令即可），同日**下放到族基**（用户：层次更准
    // ——它不碰 HandleT，只读安装标定，而标定是族级事实）。
    // **世界目标的翻滚只决定选哪支**：反解两支第三轴方向都与目标一致，常规架设剩余翻滚远小于 90°，恒取 |俯仰| ≤ 90°
    // 那支；越过 ±90°（如倒装）才换支。**云台自己的翻滚不是自由量而是被钉死的**：双轴只有两个自由度——对一束激光
    // 无所谓（光没有翻滚），换成有朝向的载荷（相机像旋、偏振轴）就要命。
    [[nodiscard]] std::optional<PanTiltModel> gimbalOf(const WorldModel &worldTarget) const
    {
        return PanTiltModel::fromOrientation(mounting_.toOrientation().inverse() * worldTarget.toOrientation());
    }

    // 启动一只本族的斗（等待器在挂起成立后调）。返 false = 设备不收（空斗 / 被占 / 未连 / 正忙）。
    // **本口是协议转换，不是薄转发**：机制层的启动口按 `Device` 的模板实参说话，而编排层只认
    // 族基——两套词汇之间要有一道翻译，翻译落在族层。这是"擦到族基为止"这条选择的账面成本。
    [[nodiscard]] virtual bool begin(const std::shared_ptr<const GMBCollector> &proto,
                                     DoneFn<GMBCollector> done,
                                     const std::shared_ptr<const DeviceLock> &lock) = 0;

    // 停机 / 撤单（等待器析构时对未结的单调）。**与 begin 同一笔账**：编排层只认族基，而停机
    // 口住 DeviceBase——族基不在那条链上（旁挂形制），故也要一道族级的口，不必再经 `device()`。
    // 可反复调用（幂等）：对交付 / 取消 / 拒收回滚三条出路一视同仁。
    virtual void stop(const std::shared_ptr<const DeviceLock> &lock) = 0;

protected:
    GMBDeviceBase() = default;
    // **非虚 + protected**：本类从不拥有对象，编排层只借指针（设备本体归装配根值持有）。
    // protected 封死 `delete (GMBDeviceBase *)p`，非虚遂安全——同 Collector 的判例。
    ~GMBDeviceBase() = default;

private:
    // 安装标定写口的验锁（NVI 可变点，族模板层一行兑现）：锁谓词 `lockMatches` 是 DeviceBase 的 protected，
    // 族基旁挂在链外够不着——数据住本类，只把"锁对不对"这一问交给链上的派生。
    [[nodiscard]] virtual bool canWriteMounting(const std::shared_ptr<const DeviceLock> &lock) const = 0;

    // 安装标定：这台云台架在哪（世界系作动量；出生态 = 水平正北）。读写全在主线程，无需同步。
    WorldModel mounting_;
};

// ── GMBDevice<HandleT>：云台族的**实现层**（模板 = 族级样板写一次）。
//    **QObject 那条基必须写在前面**（Qt 规矩），族接口旁挂在后。
//    族口在此一律 final：`device` / `collectorFor` / `begin` / `stop`（`gimbalOf` / `worldOf` / `setMounting` 住族基、非虚），以及常态灶
//    `onStream`（画角度图、交回喂斗字节）。这些是**族级管线与机制层词汇，官邸本不该认识**。
//    官邸只剩两个可变点：`makeMoveCollector`（给我一只斗）与 `decodeStream`（把一口上行解开）；
//    设备页另有两个：`makeConnectionSection` / `makeControlSection`（2026-09-14）。
// **机制层只认族基**（2026-09-12）：`Device<HandleT, GMBCollector>`，不再是具体收集器型。2026-09-16 起
// GMBCollector 本身就是族级具体类（型号收集器删除），族层遂不再有收集器模板参数。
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
// 一袋 double"（`measured()` / `target()` 改交 `optional<PanTiltModel>`）。
// **`GimbalModel` 基类不在此列**：它有两个真实的具体子类（世界系三轴、云台双轴），轴数不同，
// PoE 通用正向与关节表是被这两个现有客户用着的共享实现，不是预留。
// **也不再继承 `PanTiltModel`**（同日稍后，用户指出）：写死之后，继承来的那台模型只剩一个写者
// （常态灶把实测角摆进去）、零读者——回显要的是那一对数，反解用静态口，回程用斗交回的位形。
// 一台没人读的位姿，还带着"工作线程写、读口公开挂在设备上"的同步隐患，遂随继承一并删除。
template <HandleLike HandleT>
class GMBDevice : public Device<HandleT, GMBCollector>, public GMBDeviceBase
{
protected:
    using Base = Device<HandleT, GMBCollector>;

public:
    // **官邸把自己的行程交进来**（2026-09-21）：云台系目标角的输入框上下限用它。
    // 行程由官邸按协议定、族基不抄数（见 SO3.h 的「范围小解耦」），所以只能从这儿递进来。
    //
    // **「改动即设定」的接线在这里，不在界面代码里**：那是界面的事，而「改了标定就写进去」
    // 是设备自己的规矩，两张皮（Widgets / QML）都得有——放构造体才两边都不漏。
    // PMF，receiver = 本设备；valueEdited(double) → 无参槽（信号实参多于槽，Qt 允许）。
    explicit GMBDevice(const double panMin, const double panMax, const double tiltMin, const double tiltMax,
                       QObject *parent = nullptr)
        : Base(parent),
          targetPan_(QStringLiteral("水平角（°）"), 0.0, panMin, panMax, this->log().poster()),
          targetTilt_(QStringLiteral("俯仰角（°）"), 0.0, tiltMin, tiltMax, this->log().poster())
    {
        QObject::connect(&mountAzimuth_, &DoubleParamForLineEdit::valueEdited, this, &GMBDevice::applyMounting);
        QObject::connect(&mountElevation_, &DoubleParamForLineEdit::valueEdited, this, &GMBDevice::applyMounting);
        QObject::connect(&mountRoll_, &DoubleParamForLineEdit::valueEdited, this, &GMBDevice::applyMounting);
    }

    // 旁挂形制的接线：本类**是**一台 Device，故 `*this` 隐式上行即得 DeviceBase 面。
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final：管线是族级不变量，型号无权改）。本口只剩"造哪只斗"这一个决定——交给官邸的
    // makeMoveCollector（它查本台行程），造完即入堆、擦到族基份额交出。
    // **皮与可变点分开**：makeMoveCollector 是型号的私有可变点（NVI），本口是族基上的公开契约，在此把份额转成只读交出。
    // **公开而非私有**：它在族基上就是公开契约，拿具体官邸引用的调用点（型号专属 Dock）同样
    // 有资格调——覆写降级成私有会让访问检查按静态类型把它们挡在门外。NVI 的私有是给**可变
    // 点**留的，不是给族口留的。
    // （2026-09-15 起收位形：世界角 → 位形的换算与安装标定整个留在族基 gimbalOf，本口不再碰几何。）
    [[nodiscard]] std::shared_ptr<const GMBCollector> collectorFor(const std::optional<PanTiltModel> &target) final
    {
        // **原物递交，不代客解引用**（本仓铁律）：判空是**造斗方**的事——空位形只有一种造法（造不出来）。
        return this->makeMoveCollector(target);
    }

private:
    // 安装标定写口的验锁：锁谓词是机制层的 protected，本层是它的派生，够得着（数据与写口在族基）。
    [[nodiscard]] bool canWriteMounting(const std::shared_ptr<const DeviceLock> &lock) const final
    {
        return this->lockMatches(lock);
    }

public:

    // （**`order` 已退役，2026-09-09**：它曾把一只按值传来的斗入堆成族份额。造斗口一律改返
    //  份额之后，那一步就地已经做完了——型号专有下单直接把官邸的具名造斗口交给等待器：
    //  `co_await RunAwaiter{lock, ptz, ptz.makeCollector(meta)}`，隐式上行，中间不经任何转手。）

    // 启动：份额原物直转机制层的 start。本口如今**一个字的活都没干**，只把族级词汇原样递进去
    // ——转型随"机制层只认族基"消失，判空随"start 收份额"回到了原语体内（本仓铁律：传递端零
    // 代劳，判空 / 解引用全归使用端）。留着它是因为它是**协议转换的落点**：机制层的启动口按
    // `Device` 的模板实参说话，编排层只认族基，两套词汇之间要有一道翻译——哪天两边再分岔，
    // 翻译还得写在这儿。
    [[nodiscard]] bool begin(const std::shared_ptr<const GMBCollector> &proto,
                             DoneFn<GMBCollector> done,
                             const std::shared_ptr<const DeviceLock> &lock) final
    {
        return this->start(proto, std::move(done), lock);
    }

    // 停机：族口直转机制层。两个基类各有一个同签名的 `stop` 虚口（族基一个、DeviceBase 一个），
    // 本定义**同时覆写两者**——于是拿族基引用和拿设备引用调到的是同一份实现。
    void stop(const std::shared_ptr<const DeviceLock> &lock) final { Base::stop(lock); }

    // ── 设备页：DeviceBase 的三口在本族落地（final）──────────────────────────────
    // 图表：本族只有一张角度时间窗（**住族层**——两台云台交出的回显形状一样，放这里都自动有图）。
    // 怎么摆那一份 QML 也住族层：就一张图，铺满即可。
    [[nodiscard]] QList<QQuickItem *> chartItems() final { return {angleChart_.item()}; }
    [[nodiscard]] QUrl chartsQml() final { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/GimbalCharts.qml")); }

    // 分区仍是**族三块**，但中间那块 2026-09-21 扩权了（用户提的）：
    //   · 设备连接   —— 官邸给 URL（串口 / 网口，形制各异）
    //   · **状态与定位** —— 族层那一份，两台云台一字不差：实时角度 + 安装标定 + 前往云台系 +
    //     前往世界系 + 立即停止。**凡是每台云台都有的，都收在这里**，于是视强也自动有了"前往世界角"
    //     （从前只有铭辰有，纯属两边各写各的）。
    //   · 设备控制   —— 官邸给 URL，只剩**这台特有的**动作。
    [[nodiscard]] QList<QUrl> sectionUrls() final
    {
        return {connectionQml(), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/GimbalSection.qml")), controlQml()};
    }

    // 角度图的 QObject 面：状态展示那份 QML 接它的 appended 信号（实时角度与角度图同一条通路，
    // 不另开信道）。Q_OBJECT 不能模板化，故 Q_PROPERTY 那一行落在各官邸，读口在这儿写一次。
    [[nodiscard]] QObject *angleChartObj() { return &angleChart_; }

    // 族级参数的 QObject 面（GimbalSection.qml 读它们；Q_PROPERTY 那几行落在各官邸——Q_OBJECT 不能模板化）。
    [[nodiscard]] QObject *mountAzimuthParam() { return &mountAzimuth_; }
    [[nodiscard]] QObject *mountElevationParam() { return &mountElevation_; }
    [[nodiscard]] QObject *mountRollParam() { return &mountRoll_; }
    [[nodiscard]] QObject *targetPanParam() { return &targetPan_; }
    [[nodiscard]] QObject *targetTiltParam() { return &targetTilt_; }
    [[nodiscard]] QObject *targetAzimuthParam() { return &targetAzimuth_; }
    [[nodiscard]] QObject *targetElevationParam() { return &targetElevation_; }

    // 两个输入框合起来就是**一个目标位形**——族层交出去的是位形对象，不是两个角度数值
    // （"族层不拿角度数值当接口"，同 collectorFor / gimbalOf / worldOf 的口径）。
    // 空 = 这对角不构成合法位形。铭辰的单轴前往从这只位形里取它要的那根轴。
    [[nodiscard]] std::optional<PanTiltModel> targetPose() const
    {
        return PanTiltModel::at(targetPan_.value(), targetTilt_.value());
    }

    // ── 族级动作：**直发，不造斗、不拿锁、不等到位**（与设备页其余动作同规矩）──────────────
    // 验锁统一在机制层 `Device::send`（canEngage）：被任务占着一律拒并记日志。
    // 三口都是**非虚**的族级实现；**型号只填「怎么发」两个私有可变点**（NVI）。
    // Q_OBJECT 不能模板化，故各官邸各写一行转发槽把它们摆上 QML 的台面（本仓库既有形制）。
    void goGimbal()
    {
        // **空的 optional 原样往下走**：判空归使用端（口径同 makeMoveCollector / collectorFor），
        // 解不出位形由官邸的 issueGoTo 拒发并记一条——本层不代客解引用。
        issueGoTo(targetPose(), QStringLiteral("前往云台角（水平 %1°，俯仰 %2°）")
                                    .arg(targetPan_.value(), 0, 'f', 2)
                                    .arg(targetTilt_.value(), 0, 'f', 2));
    }

    void goWorld()
    {
        const auto aim = WorldModel::at(targetAzimuth_.value(), targetElevation_.value());
        if (!aim)
        {
            // 这一条判的是**本层自己的输入**（两个数构不构成一个世界朝向），不是替谁判空。
            this->log().post(QStringLiteral("目标角度不在世界系定义域内"));
            return;
        }
        // 世界角 → 云台角（减安装标定 + 逆运动学）走族口 gimbalOf，不造斗。
        // 解不出位形**不在这儿拦**：空的 optional 原样交下去，由官邸拒发并记一条。
        const auto pose = this->gimbalOf(*aim);
        QString what = QStringLiteral("前往世界角（方位 %1°，高度 %2°）")
                           .arg(targetAzimuth_.value(), 0, 'f', 2)
                           .arg(targetElevation_.value(), 0, 'f', 2);
        // 读这只 optional 是为了**本层自己那句话**（实机复盘时"换算成了多少"最要紧），
        // 不是替官邸做发不发的决定——后者仍在官邸手里。
        if (pose)
            what += QStringLiteral(" → 云台（水平 %1°，俯仰 %2°）")
                        .arg(pose->pan(), 0, 'f', 2)
                        .arg(pose->tilt(), 0, 'f', 2);
        issueGoTo(pose, what);
    }

    void stopMotion() { issueStop(); }

private:

    // ── 常态灶：本层接管（2026-09-13 用户裁定）──────────────────────────────────
    // [worker] 模板层 `onStream` 的族级落地，**final**：每一口上行都过，有没有 run 都照跑。
    // 型号只做一件事：`decodeStream` 把字节解成**实测位形**（2026-09-16：官邸直接交位形）。本层拿它做两件事：
    //   · 投回主线程换世界角、画角度图（设备页的实时角度也取自那条通路）；
    //   · 返回给机制层喂斗（喂料类型 = GMBCollector::Feed = PanTiltModel）。
    //
    // **2026-09-25：0.5 s 采样节拍删除，每一口都画、都喂。**
    // 那个节拍不是为了省事，是旧判据的**承重件**：从前判到位要看"相邻两次采样彼此够近"，而俯仰 2°/s 时
    // 相邻 10 ms 两帧只差 0.02°、比 0.05° 的容差还小 —— 运动中的云台看起来也是静止的，于是必须把相邻两次
    // 拉开到 0.5 s（差 1°）才分得出来。判据一换成"进容差圈后稳住多久"（GMBCollector），采样密度就与结论
    // 无关了，承重件随之作废，本口遂回到"解出来就交出去"。
    // **代价明码**：MCZT 回显 100~200 Hz，角度图的投喂频率因此涨了两个数量级。已在图那头结清（同日）：
    // SeriesChart::thinned 每帧按像素列抽稀，角度图的窗又从 10 分钟收到 2 分钟。本口不设节拍是有意的
    // ——限频属于"这张图想看多细"，那是图的事；常态灶只负责把解出来的每一格都交出去。
    // （2026-09-16 曾把实测角写进继承来的 PanTiltModel 当"实时位形"；零读者，随继承一并删除。）
    // **final 的代价**：官邸不再能覆写常态灶；型号的额外解析（如 MCZT 的 BIT 报警日志）在 decodeStream 里做。
    [[nodiscard]] std::optional<PanTiltModel> onStream(const QByteArray &raw) final
    {
        ++rxRaw_; // ⚠探针：**每一口上行都算**，分母在这儿（见 probeRx）
        auto pose = decodeStream(raw);
        if (!pose)
            return std::nullopt;
        // 时间戳盖在收到这一口的工作线程上（排队到主线程会晚）；世界角换算要读 mounting_ [主]，故投回主线程再算。
        // 上下文对象 = 本设备（QObject）：设备先亡则排队中的调用随之作废，捕获裸 this 由此成立（receiver = 自身）。
        const double tSec = QDateTime::currentMSecsSinceEpoch() / 1000.0;
        probeRx();

        // ── 显示投递：**攒批 + 单发在途**（2026-09-28 用户定）──────────────────────────
        // **病根：跨线程事件队列我们控制不了。** `Qt::QueuedConnection` 的队列是无界的，也没有
        // 任何接口能问它"现在积了几个" ⇒ 只能在**投递之前**下手。
        // 而**积压是守恒量**：稳态下进 == 出（设备发多少我们处理多少），要排空得出 > 进，而出的
        // 上限就是进 ⇒ **一次卡顿攒下的积压永远不会自己排空**。实机现象正是如此：短跑对得上，跑
        // 几十分钟后（中间总会有一次切页 / 拖窗 / VTK 渲染的卡顿）就固定差 3~4 秒且**不再恢复**，
        // 直到重连。不是线性增长，是阶跃之后钉死。
        //
        // **办法：队列里永远只有一发。** 解出来的格子先攒进 plotBuf_，若已有一发在途（plotPosted_）
        // 就搭它的车，不再另投。主线程那头一次把攒下的整批取走 ⇒ **队列长度恒为 0 或 1，与主线程
        // 快慢无关**，积压再也无处生长。
        // 缓冲封顶 kPlotBatchMax 格、溢出丢最旧 ⇒ 最老的一格也不超过 ~1 s，这就是"间隔不超过 1s"。
        //
        // **为什么是攒批而不是"抹掉旧的只留最新"**（用户原提案）：后者是本形的 kPlotBatchMax == 1
        // 特例。攒批的机件一模一样（同一把锁、同一面旗），却在卡顿期保住了纵深——而纵深在这里不是
        // 白留的：抽稀按像素列取首末两点，一段被抹平的区间会让那几列的折线失去形状。
        //
        // **只管显示，不碰喂斗**：判到位走的是本函数的**返回值**（worker 上同步喂给收集器），
        // 一格不少。溢出丢的只是图上的格子。
        //
        // **这是全仓第一把锁**，破例的理由：本仓的跨线程纪律是"队列信号 + 闭包携份额"，而此处要解的
        // 恰恰是"队列本身不可控"——同一条队列不能既是病灶又是药。锁只护 append 与 swap 两下，
        // 主线程侧持锁时间 = 一次 vector::swap，争用可忽略。
        bool post = false;
        {
            const std::lock_guard lk(plotMx_);
            if (plotBuf_.size() >= kPlotBatchMax)
            {
                plotBuf_.erase(plotBuf_.begin()); // 丢最旧：图要的是"现在"，不是补全过去
                ++plotSkipped_;                   // ⚠探针：非零 = 曾经卡顿到攒满，那一刀的现场
            }
            plotBuf_.emplace_back(tSec, *pose);
            post = !std::exchange(plotPosted_, true);
        }
        if (post)
            QMetaObject::invokeMethod(this, [this] { drainPlot(); }, Qt::QueuedConnection);
        return pose; // 同一格位形喂斗
    }

    // [主] 把攒下的一批画出来。**清旗排在 swap 之前**：清完之后 worker 新来的格子会另投一发，
    // 任何一格都不会滞留在缓冲里等"下一格来捎"。代价只是偶尔多一发（那一发取到空批，for 空转），
    // 而主线程的事件是串行的，多投不会重入。
    void drainPlot()
    {
        std::vector<std::pair<double, PanTiltModel>> batch;
        {
            const std::lock_guard lk(plotMx_);
            plotPosted_ = false;
            batch.swap(plotBuf_);
        }
        for (const auto &[t, p] : batch)
            plotAngles(t, p);
    }

    // ══ ⚠ 诊断探针（2026-09-28 加，查"实机已停、图上还在跑好几秒"；定位完就删）═══════════
    // **两端各量一个数，就能把积压定位在时间戳的哪一侧**（时间戳盖在上面那行、worker 上）：
    //   · [worker] 包率与到达节奏 —— 上游（Npcap 内核缓冲 / 批量投递）的账；
    //   · [主]     队列滞后 = 落图那一刻 − 盖戳那一刻 —— 下游（主线程事件队列）的账。
    // 判读：
    //   包率 ≈ 协议标称 & 滞后大    ⇒ 积压在主线程队列
    //   包率 ≈ 协议标称 & 滞后 ≈ 0  ⇒ 两头都不积压，延迟另有来源
    //   包率只有一半               ⇒ 上游丢或压，再去拿 pkthdr->ts / pcap_stats 细分
    // **最大间隔**那一项专门看批量投递：`to_ms=100` 会让包成批到达（一批约 20 个，间隔 ~100 ms），
    // 那会把本该相隔 5 ms 的采样盖上几乎相同的时间戳 —— 横轴口径问题，与延迟是两件事。
    void probeRx()
    {
        using namespace std::chrono;
        const auto now = steady_clock::now();
        if (rxLast_.time_since_epoch().count() != 0)
            rxMaxGapMs_ = std::max(rxMaxGapMs_, duration<double, std::milli>(now - rxLast_).count());
        rxLast_ = now;
        ++rxCount_;
        if (rxWindow_.time_since_epoch().count() == 0)
            rxWindow_ = now;
        const double elapsed = duration<double>(now - rxWindow_).count();
        if (elapsed < 10.0)
            return;
        this->log().post(
            QStringLiteral("⚠探针 [worker] 上行 %1 包 = %2 包/s，解出位形 %3（%4%），丢弃显示 %5 格，最大到达间隔 %6 ms")
                .arg(rxRaw_)
                .arg(rxRaw_ / elapsed, 0, 'f', 1)
                .arg(rxCount_)
                .arg(rxRaw_ ? 100.0 * rxCount_ / rxRaw_ : 0.0, 0, 'f', 0)
                .arg(plotSkipped_)
                .arg(rxMaxGapMs_, 0, 'f', 1));
        rxRaw_ = 0;
        plotSkipped_ = 0;
        rxCount_ = 0;
        rxMaxGapMs_ = 0.0;
        rxWindow_ = now;
    }

    // [worker] **型号该填**：一口上行 → 实测位形（云台系）。
    //   · **空** = 这一口没有可交的角度（不是角度上报 / 校验不过 / 两轴还没凑齐 / 出了位形范围）；
    //     本口是族层接口，官邸在此摆位形合乎"位形只在接口处出现"。
    // **非 const**：型号要攒另一根轴（sqaf 的 Pelco 应答经、纬分帧），MCZT 还要记报警状态。
    // **不是纯虚**：本口在工作线程上被 onStream 调用，而 Handle 最后才停——本层析构期间动态类型已退回本层，
    // 纯虚即 purecall（判例"析构兜底路径上的虚函数不得纯虚"）。
    // 默认交空：不回显、不喂。代价明码：官邸漏写不再编不过，只会静默无回显、斗永不判齐。
    [[nodiscard]] virtual std::optional<PanTiltModel> decodeStream(const QByteArray &)
    {
        return std::nullopt;
    }

    // 本层另一个可变点：照本次**位形**造一只斗（速度等型号侧默认值就地取自家宪法）。
    // 私有虚 = NVI 可变点（派生只实现、不调用）。返族级收集器份额（2026-09-16 起型号不再有收集器类：
    // 官邸只把启动 / 停机指令、容差、时限交给 GMBCollector）。
    // 注意形参是**云台位形**不是世界朝向——换算那一步由调用方经族基 gimbalOf 做完。越出本台行程同样返空份额。
    //
    // **形参带着 optional 那一格**（2026-09-12，本仓铁律"代客解引用害人害己"）：空 = 解不出位形，
    // 此时**返空份额**——而后 `begin` 拒收 → 等待器整批判败 → 协程报失败，是响的。
    // 代价如实记：这一句守卫每台官邸各写一遍，而它表达的是**族级**不变量。换来的是调用点没有
    // `*`——传递端不替使用端做判空与解引用，那是禁令的原话。
    [[nodiscard]] virtual std::shared_ptr<GMBCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const = 0;

    // [主] 设备页的两个可变点（官邸填）：设备连接、设备控制两块分区，**现做现交**（交出即归设备页）。
    // 状态展示、安装标定、两组前往、停止都是族级的，本层自己做（见 sectionUrls 交出的 GimbalSection.qml）。
    // ── 型号可变点：族级那三个动作"怎么发"（NVI，私有）──────────────────────────────
    // 两台云台的报文形制差得远（Pelco-D 扩展命令 vs EB90 两轴定位帧），速度用哪个参数也各管各的，
    // 故族层只管"要去哪"，成帧与下发整个交给官邸。what = 记日志用的人话。
    //
    // **收 optional**（2026-09-21 用户）：上游那几处拿到的本来就是 optional（targetPose / gimbalOf），
    // 族层不替官邸解引用——**判空归使用端**（见记忆 feedback_no_courtesy_deref），
    // 口径与同族的 makeMoveCollector / collectorFor 一致：空份额原样往下走，失败路是响的。
    virtual void issueGoTo(const std::optional<PanTiltModel> &target, const QString &what) = 0;
    virtual void issueStop() = 0;

    // 设备连接 / 设备控制两块：官邸交自己那份 .qml 的 URL。
    [[nodiscard]] virtual QUrl connectionQml() const = 0;
    [[nodiscard]] virtual QUrl controlQml() const = 0;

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
    // 官邸交来的就是位形（decodeStream），世界角走族基 worldOf（正向）；换不出则记 NaN，曲线断开。
    void plotAngles(const double tSec, const PanTiltModel &pose)
    {
        // ⚠ 诊断探针（见 probeRx）：从 worker 盖戳到此刻落图，中间隔了多久 = 主线程队列的积压。
        {
            const double lagMs = (QDateTime::currentMSecsSinceEpoch() / 1000.0 - tSec) * 1000.0;
            plotMaxLagMs_ = std::max(plotMaxLagMs_, lagMs);
            plotSumLagMs_ += lagMs;
            ++plotCount_;
            if (!plotWindow_.isValid())
                plotWindow_.start();
            if (plotWindow_.elapsed() >= 10000)
            {
                this->log().post(QStringLiteral("⚠探针 [主] 落图 %1 次 / %2 s，队列滞后 平均 %3 ms，最大 %4 ms")
                                     .arg(plotCount_)
                                     .arg(plotWindow_.elapsed() / 1000.0, 0, 'f', 1)
                                     .arg(plotCount_ ? plotSumLagMs_ / plotCount_ : 0.0, 0, 'f', 1)
                                     .arg(plotMaxLagMs_, 0, 'f', 1));
                plotCount_ = 0;
                plotSumLagMs_ = 0.0;
                plotMaxLagMs_ = 0.0;
                plotWindow_.restart();
            }
        }
        constexpr double nan = std::numeric_limits<double>::quiet_NaN();
        const auto world = this->worldOf(pose);
        angleChart_.append(tSec, pose.pan(), pose.tilt(), world ? world->azimuth() : nan,
                           world ? world->elevation() : nan);
    }

    // ══ ⚠ 诊断探针的账本（2026-09-28，定位完连同 probeRx / plotAngles 里那一块一起删）══
    std::chrono::steady_clock::time_point rxLast_{};   // [worker] 上一包到达时刻
    std::chrono::steady_clock::time_point rxWindow_{}; // [worker] 本统计窗起点
    int rxRaw_ = 0;   // [worker] 上行包（分母）
    int rxCount_ = 0; // [worker] 其中解出位形的
    int plotSkipped_ = 0;
    double rxMaxGapMs_ = 0.0;
    QElapsedTimer plotWindow_; // [主]
    int plotCount_ = 0;
    double plotSumLagMs_ = 0.0;
    double plotMaxLagMs_ = 0.0;

    // [worker 攒 / 主取走] 显示投递的攒批缓冲。机理见 onStream 那段长注。
    // 100 格 ≈ 1 s @100 Hz：缓冲里最老的一格不超过这个岁数，溢出丢最旧。
    // 置 1 即退化成"只留最新"（用户原提案）——机件不变，只是没了纵深。
    static constexpr std::size_t kPlotBatchMax = 100;
    std::mutex plotMx_;
    std::vector<std::pair<double, PanTiltModel>> plotBuf_; // 护于 plotMx_
    bool plotPosted_ = false;                              // 护于 plotMx_：队列里是否已有一发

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

    // [主] 「前往」的两组目标角（2026-09-21 从两台官邸各自的那份上收到族层——每台云台都有）。
    // 云台系那对的上下限是**本台行程**，由官邸经构造实参递进来（见 ctor）；世界系那对是模型本身的
    // 定义域，两台一样，故直接读 WorldModel 的关节。
    inline static const WorldModel kWorld{};
    DoubleParamForLineEdit targetPan_;  // 在 ctor 的初始化列表里造（上下限来自实参）
    DoubleParamForLineEdit targetTilt_;
    DoubleParamForLineEdit targetAzimuth_{QStringLiteral("世界方位（°）"), 0.0, kWorld.axis(0).min(),
                                          kWorld.axis(0).max(), this->log().poster()};
    DoubleParamForLineEdit targetElevation_{QStringLiteral("世界高度（°）"), 0.0, kWorld.axis(1).min(),
                                            kWorld.axis(1).max(), this->log().poster()};

};
