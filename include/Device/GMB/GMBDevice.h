#pragma once
#include <chrono>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QList>
#include <QQuickItem> // 图表 item 的 QML 面（chartItems）
#include <QUrl>

#include "Algorithm/Geometry/GimbalModel.h"                // WorldModel / GimbalModel（位姿即模型实例）
#include "Device/Base/DeviceBase.h" // DeviceBase / Device<H,C>
#include "Device/Base/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike
#include "Device/GMB/GMBCollector.h"          // 族级具体收集器（喂位形、判到位 + 驻留）
#include "Chart/GMBAngleChart.h"                // 角度时间窗图 + 实时角度读数（族层持有 / 族层做分区）

// ============================================================
// GMBDevice.h — **云台族**的两层：纯接口族基 GMBDeviceBase（编排层拿的就是它）+ 模板族层
// GMBDevice<HandleT>（族级实现写一次）。
//
// **为什么要有族，以及族分在哪**：编排层要能对"任意型号、任意台数"的云台下单，那就得有一个
// 能同时指向 SqafDevice 与 McztDevice 的指针 —— 即类型擦除，即非模板基类。而"是云台还是采集
// 卡"这件事编排层**必须**知道（任务的形状就是"一台云台配一台卡"），"是哪个型号"则**不该**
// 知道（知道了就被型号污染，加一个型号就要改编排层）。族基正落在这两句话之间。
//
// **族是旁挂的，不串在设备链上**（用户定）：
//     GMBDeviceBase（不继承任何东西）
//     Device<HandleT, GMBCollector> : DeviceBase : QObject      ← 机制链，一个字不动
//     GMBDevice<HandleT> : Device<H, GMBCollector>, GMBDeviceBase  ← 在此汇合
//     官邸 : GMBDevice<...>
// **不菱形**：族基不继承 DeviceBase，故官邸只有一份 DeviceBase 子对象。**QObject 也只有一份**
// （Qt 禁止多重继承 QObject；族基不是 QObject，且 QObject 那条基必须写在前面）。
// 代价一：族基指针够不到锁与停机（`tryLock` / `stop` 是 DeviceBase 的），故本类留一口
// `device()` 交出自己的 DeviceBase 面，由族模板层一行实现。
// 代价二：族基永远不能是 QObject，族级信号发不了。能走的路：借 `device()` 交出的 DeviceBase 面发——前提是
// 那信号在机制层站得住（`taskSettingChanged`"任务会读的设置变了"两族都可能发，站得住；"云台到位了"
// 站不住，那种只能挂在官邸或另开一个非 QObject 的观察者口）。
// （不做成串链形 `Device<H,C,BaseT=GMBDeviceBase>`——单链、族基指针免费上行、族基还能带
// Q_OBJECT——是因为机制层的基类可配置这件事本身不可接受，且那套形制在本仓库无先例、扩展性
// 未知（用户定）。两条代价遂如上明码记账。）
//
// **族口只装交集**：族内每台都有的动作才进族基。MCZT 的扇扫 / 循环、sqaf 的方向键连动都不在此
// （族口带上它们，另一台就填不出参数——族级验收条件是"无一字段是某成员填不出的"）。要用型号
// 专有能力，得由认识型号的那层下单（型号自己的设备页分区，或一条明说"这条任务认 Mczt"的专用
// 编排）。这不是漏洞，是换取"任意型号任意台数"的价钱。
// ============================================================

// ── GMBDeviceBase：云台族的**契约**（不继承任何东西 = 编排层的擦除口）。各口都不碰 HandleT，
//    故本类不必是模板：
//      · device —— 交出自己的 DeviceBase 面。**旁挂形制的必需口**：编排层拿族基引用要加锁
//        （锁请求收 DeviceBase&），而族基不在那条链上，只能由实现方把 this 交出来。
//      · collectorFor —— **下单 = 照一个云台位形交出一只斗**（数据，不是行为）；越出本台行程由
//        官邸拒收（空份额）。编排层把它连同本族基一起交给 `RunAwaiter<GMBDeviceBase>`。
//      · begin / stop —— 启动那只斗 / 撤单。等待器在挂起成立后调 begin 一次（返"设备收不收"），
//        析构时对未结的单调 stop。
//      · setMounting / mounting —— 安装标定（写口验锁）。
//      · gimbalOf / worldOf —— 世界朝向 ⇄ 云台位形（含安装标定），一去一回，**两边都只认位形**。
//      · hasSlipRing —— 方位轴有没有滑环（机械事实，官邸答）。
//
// **几何换算住本类**（用户定：层次更准）：`mounting_` 私有持有，`gimbalOf`（反解）/ `worldOf`
// （正向）/ `setMounting` 都是非虚的族级实现——它们不碰 HandleT。setMounting 要验锁，而锁谓词是
// DeviceBase 的 protected、旁挂的族基够不着，故只留一个私有纯虚 `canWriteMounting` 交模板层兑现。
//
// **收集器是收集器，位形是位形**（用户定）：族口里没有"收斗、在里面取位形"的混合口——
// `collectorFor` 收位形，从斗取位形（`measured()` / `target()`）是调用方的事；
// 世界角 → 位形（gimbalOf）→ 造斗（collectorFor，官邸查行程）各是一步。
// **族基不碰角度数值**（用户定）：本类只经手 `WorldModel` / `PanTiltModel` 两个类型，不读其中
// 任何一个 double。所以它也不替任务排行进顺序——那由人工在任务页排；将来要自动排，归官邸。
class GMBDeviceBase
{
public:
    // 本族的收集器基（`RunAwaiter<GMBDeviceBase>` 由此取账本的元素型——族基是非模板类，
    // 故这条别名就是等待器"存得下"的全部依据）。
    using CollectorBase = GMBCollector;

    // ── pcap 读取政策：**族级常量** ──────────────────────────────
    // 住族基而不是型号宪法：这两个数由**本族的流量形状**决定，不由型号决定——任何一台
    // 走网口的云台都是"小包、恒速、不成批"，换个厂家也一样。型号夹里只该留协议事实。
    // 串口云台用不上这两个数（SerialHandle 不读），留着是零成本的两个 constexpr。
    //
    //   · **20 ms 唤醒** = 上报周期（100 Hz）的两倍。延迟由它**独自**决定：Npcap 默认
    //     mintocopy = 16 KB，而本族 100 Hz × 约 80 B/包 ≈ 8 KB/s，攒满要两秒——**永远是
    //     超时先到**（实测坐实：to_ms = 100 时 113 ms 的团簇 100% 来自它）。
    //   · **1 MB 缓冲** = 约 128 秒余量。缓冲大小**不参与交付条件**（交付看 mintocopy ‖ 超时），
    //     调小它一毫秒延迟都省不下；两个旋钮是正交的——**降延迟靠更频繁地唤醒，防丢包靠更大的
    //     环**（用户定）。大环唯一的反方向风险是 bufferbloat，而那要求消费端被限速；本链的消费端
    //     是 worker 跑 pcap_loop、无节拍，吞吐远高于 100 包/秒，卡顿后毫秒级清空。
    //（别误用"积压是守恒量"那条——它说的是被事件循环限速的**主线程队列**，不是内核环。）
    static constexpr std::chrono::milliseconds kPcapReadTimeout{20};
    static constexpr int kPcapKernelBufferBytes = 1024 * 1024;

    // 交出 DeviceBase 面（族模板层一行实现：`return *this;` 走隐式上行）。
    [[nodiscard]] virtual DeviceBase &device() noexcept = 0;

    // ── 这台云台的方位轴上有没有滑环（铭辰有、视强没有）───────────────
    // **是族级特性，不是型号知识的泄漏**：每台云台都答得上（族级验收条件"无一字段是某成员填不出的"），
    // 而答案由官邸按自己的机械事实给。
    // 有滑环 = 方位可一直同向转，跨 360° 不必回绕；没有 = 线缆会绞，越过零点只能沿原路退回来。
    // **只影响编排与显示，不影响下发**：下发的是绝对位形，走哪条路是云台自己的事。今天的唯一读者是
    // 任务页（轮末那一笔怎么画、提示词怎么写）；将来自动排行进顺序也得看它。
    [[nodiscard]] virtual bool hasSlipRing() const noexcept = 0;

    // ── 安装标定：这台云台架在什么斜面上 ───────────────────────────────────────────
    // **它是设备的属性，不是任务的参数**：云台架好就不动，直到重新架设。
    // 形参是**世界系作动量**（三正交轴虚拟云台的 {方位, 高度, 翻滚}），即基座零位的朝向。
    // **这三个数都当真**：基座的翻滚是实打实的物理，歪着架就会让同一组 pan/tilt 指到别处去。
    // 出生态是水平正北架设（全零），故没标定过也跑得动——只是世界系与云台系重合。
    //
    // **验锁（lockMatches：空闲，或出示的正是持有者的令牌）**，返"写没写进去"。
    // **为什么要验**：同一束要读标定两次——去程（gimbalOf，造斗之前）与回程（worldOf，交付时换回
    // 世界朝向）。两次之间若被人改掉，去程回程用的是两份标定，风廓线里混进一束错参考系的数据，
    // 而且不响。
    // 空令牌 = "我不持锁"：云台空闲时照样写得进（没有 run 依赖它），有人持锁时一律拒。
    [[nodiscard]] bool setMounting(const WorldModel &zeroPose, const std::shared_ptr<const DeviceLock> &lock)
    {
        if (!canWriteMounting(lock))
            return false; // 有人持锁、且不是出示者：此刻有 run 依赖这份标定
        mounting_ = zeroPose;
        Q_EMIT device().taskSettingChanged(); // 任务页据此重算计划预览
        return true;
    }

    // 当前安装标定。**只读，且只读回自己写进去的那份**——界面要拿它当输入框初值
    //（界面模板由 C++ 交出，初值自然也该由 C++ 交——用户定）。
    // 住族基而不住 GMBDevice：`mounting_` 就住这儿，读口跟着值走。
    [[nodiscard]] const WorldModel &mounting() const noexcept { return mounting_; }

    // ── 世界系三轴的范围口：范围是 WorldModel 的定义本身，这里只转交——官邸的 QML 属性（Q_PROPERTY 的读口得是
    // 本对象的成员）从这六口取；标定零位、前往世界系的两个角、任务页的世界目标角，上下限都是它们。
    [[nodiscard]] static constexpr double azimuthMin() noexcept { return WorldModel::azimuthMin(); }
    [[nodiscard]] static constexpr double azimuthMax() noexcept { return WorldModel::azimuthMax(); }
    [[nodiscard]] static constexpr double elevationMin() noexcept { return WorldModel::elevationMin(); }
    [[nodiscard]] static constexpr double elevationMax() noexcept { return WorldModel::elevationMax(); }
    [[nodiscard]] static constexpr double rollMin() noexcept { return WorldModel::rollMin(); }
    [[nodiscard]] static constexpr double rollMax() noexcept { return WorldModel::rollMax(); }

    // ── 站点标定流程的默认值（标定页未做，暂无读者——用户定留着）────────────────
    // 四个测量点：水平角指令 0 / 90 / 180 / 270，隔点抬俯仰（tilt 0 / 激励 / 0 / 激励）；每点录入手机读到的
    // **全朝向**（方位 / 高度 / 翻滚三个角都要：SiteCalibration 吃相邻两点的相对转动，只有指向拼不出来）。
    // 水平角指令同时是录入框里方位角的默认（正北架设时手机本该读到的数），高度角录入框默认 0。
    // 激励角：相邻相对转轴不共线 → 手机偏差 R_offset 可解；全 0（只掰水平）退化成只解地基 R_base。
    // 条件数随激励增大而改善但边际递减、近 90° 撞万向锁，故限 [30, 60]；偏大越稳、偏小手机越不易滑。
    // 录入框的范围与零位默认不在这儿：范围就是 WorldModel 的定义（azimuthMin() 那几口转交），零位默认就是
    // mounting_ 的出生值。
    static constexpr double kCalibPan[4] = {0.0, 90.0, 180.0, 270.0};
    static constexpr double kCalibElevation = 0.0;
    static constexpr double kCalibTiltExcite = 40.0;
    static constexpr double kCalibTiltExciteMin = 30.0;
    static constexpr double kCalibTiltExciteMax = 60.0;

    // ── 正向：云台位形 → 世界朝向，R_世界 = R_安装 · R_云台 ─────────────────────────
    // 与 gimbalOf 一去一回，**两边都只认位形**：编排层先从斗上 `measured()` 取实测位形，再调本口。
    // 回程的翻滚是**被钉死的那个值**（双轴没有第三个自由度），WorldModel 如实带着它；风廓线只读
    // 方位与高度。实测俯仰越过 90°（如 MCZT 协议上沿 92°）照样换得出——那是位形环面的另一半。
    // **不验锁**：只读；它读到的标定之所以可信，是 setMounting 那一侧验锁保证的。角度图的实时
    // 世界角也走这里。
    [[nodiscard]] std::optional<WorldModel> worldOf(const PanTiltModel &pose) const
    {
        return WorldModel::fromOrientation(mounting_.toOrientation() * pose.toOrientation());
    }

    // 造斗：照一个**云台位形**造一只斗交出来——位形 → 收集器（它不让云台动，只造斗）。
    // 调用面 `co_await RunAwaiter{lock, gmb, gmb.collectorFor(位形)}`。反方向（收集器 → 位形）是
    // 收集器自己的读口 `target()`（命令位形）/ `measured()`（实测位形）——转换所需的信息全在斗里，
    // 不在设备上另开一口。
    // **收位形**：世界角 → 位形归族基 gimbalOf，调用方先换，再造斗。
    // **越出本台行程就返空份额**：官邸造斗（makeMoveCollector）时查，`begin` 随即拒收 → 等待器整批
    // 判败 → 协程报失败，是响的。建表方要**在东西动起来之前**就知道：逐个造斗，任一为空即计划无效。
    // **形参带着 optional 那一格**（本仓铁律"代客解引用"）：gimbalOf 交出的就是一格 optional，原样
    // 递下去，空 = 解不出。
    // 非 const：造斗要读官邸的可变出生属性（如型号侧默认速度），且下单本就不是只读动作。
    // 返族基份额而非具体型：族基是非模板的，具体型在此必须擦掉——**擦到族基为止**，编排层的
    // 账本遂族级有型（等待器直接交回一支 `shared_ptr<const GMBCollector>` 的名单）。
    [[nodiscard]] virtual std::shared_ptr<const GMBCollector> collectorFor(const std::optional<PanTiltModel> &target) = 0;

    // 世界角 → 云台位形（反解）：R_云台 = R_安装⁻¹ · R_世界(目标)，再由 `PanTiltModel::fromOrientation`
    // 解出。`worldOf` 的去程，**不造斗**（设备页的"前往世界角"只要位形、直发即可，不需要结果）。
    // 交出的是位形（水平 [0,360)、俯仰 (−180°,180°]），按剩余翻滚选支。
    // **不查本台行程**：行程是型号的事，官邸造斗 / 组包时验这个位形在不在自己的范围内（"小解耦"：
    // 两边不互抄数）。**住族基**：它不碰 HandleT，只读安装标定，而标定是族级事实。
    // **世界目标的翻滚只决定选哪支**：反解两支第三轴方向都与目标一致，常规架设剩余翻滚远小于 90°，
    // 恒取 |俯仰| ≤ 90° 那支；越过 ±90°（如倒装）才换支。**云台自己的翻滚不是自由量而是被钉死的**：
    // 双轴只有两个自由度——对一束激光无所谓（光没有翻滚），换成有朝向的载荷（相机像旋、偏振轴）
    // 就要命。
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

    // 停机 / 撤单（等待器析构时对未结的单调）。**与 begin 同一笔账**：编排层只认族基，而停机的实现住机制层
    // Device<>——族基不在那条链上（旁挂形制），故停机虚口立在这里（全仓唯一的一枚，纯虚），族模板层转到机制层。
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
//    族口在此一律 final：`device` / `collectorFor` / `begin` / `stop`（`gimbalOf` / `worldOf` /
//    `setMounting` 住族基、非虚），以及常态灶 `onStream`（画角度图、交回喂斗的位形）。这些是
//    **族级管线与机制层词汇，官邸本不该认识**。
//    官邸的可变点（全私有虚）：`makeMoveCollector`（给我一只斗）、`decodeStream`（把一口上行
//    解开）、`issueGoTo` / `issueStop`（设备页直发怎么发）、`connectionQml` / `controlQml`（两块分区）。
// **机制层只认族收集器**：`Device<HandleT, GMBCollector>`。GMBCollector 是族级具体类，本层没有
// 收集器模板参数，`begin` 里也没有任何转型。代价是热路径（`feed`）上的虚派发——量级很小：云台
// 上行百赫兹、每口两次虚派发，与同一条路上的 pcap 拷贝、协议解析、大端读、角度换算相比排不上号。
// 换来的层次是实的：**DeviceBase / Device 这一级不认识任何官邸知识，最多认到族**。
//
// **装配模型写死 `PanTiltModel`**（用户定）：不设"模型类型"模板口——那是在为"下一台可能不是
// pan-tilt"的云台预留，而下一台还没遇到。**没遇到就不知道抽象里哪些是缺的、哪些是多余的**
// （MCZT 是前车之鉴：协议分层自以为干净，接上网口云台才发现要另立族与换耦层才真正解开）。
// 拿一台虚拟设备去试这个抽象也不划算：试完删掉，留下的抽象反而没人看得懂。功能不留多余，
// 缺的等真遇到了再加。
// **`GimbalModel` 基类不在此列**：它有两个真实的具体子类（世界系三轴、云台双轴），轴数不同，
// PoE 通用正向与关节表是被这两个现有客户用着的共享实现，不是预留。
// **设备不继承 `PanTiltModel`**（用户定）：一台挂在设备上的"实时位形"没有读者——回显要的是那
// 一对数，反解用静态口，回程用斗交回的位形——却带着"工作线程写、读口公开"的同步隐患。
template <HandleLike HandleT>
class GMBDevice : public Device<HandleT, GMBCollector>, public GMBDeviceBase
{
protected:
    using Base = Device<HandleT, GMBCollector>;

public:
    // **官邸把自己的行程交进来**：云台系目标角的输入框上下限用它。
    // 行程由官邸按协议定、族基不抄数（见 GimbalModel.h 的「设备行程不在这儿」），所以只能从这儿递进来。
    // 角度图要的两个事实也从这儿递：`uplinkInterval` = 回显间隔（协议事实，住宪法）、`angleWindow` = 图看多长
    // （显示决定，官邸定）。族层只转交，环长由图自己算——走的是与 panMin/panMax 同一条路：型号把事实递上来，
    // 族层拿它装配通用件。
    explicit GMBDevice(const double panMin, const double panMax, const double tiltMin, const double tiltMax,
                       const std::chrono::milliseconds angleWindow, const std::chrono::milliseconds uplinkInterval,
                       QObject *parent = nullptr)
        : Base(parent), panMin_(panMin), panMax_(panMax), tiltMin_(tiltMin), tiltMax_(tiltMax),
          angleChart_(angleWindow, uplinkInterval)
    {
    }

    // 旁挂形制的接线：本类**是**一台 Device，故 `*this` 隐式上行即得 DeviceBase 面。
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final：管线是族级不变量，型号无权改）。本口只有"造哪只斗"这一个决定——交给官邸的
    // makeMoveCollector（它查本台行程），造完即入堆、擦到族基份额交出。
    // **皮与可变点分开**：makeMoveCollector 是型号的私有可变点（NVI），本口是族基上的公开契约，
    // 在此把份额转成只读交出。
    // **公开而非私有**：它在族基上就是公开契约，拿具体官邸引用的调用点同样有资格调——覆写降级成
    // 私有会让访问检查按静态类型把它们挡在门外。NVI 的私有是给**可变点**留的，不是给族口留的。
    // 本口不碰几何：世界角 → 位形的换算与安装标定整个在族基 gimbalOf。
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

    // 启动：份额原物直转机制层的 start。本口**一个字的活都没干**，只把族级词汇原样递进去——判空
    // 在 start 的体内（本仓铁律：传递端零代劳，判空 / 解引用全归使用端）。留着它是因为它是**协议
    // 转换的落点**：机制层的启动口按 `Device` 的模板实参说话，编排层只认族基，两套词汇之间要有
    // 一道翻译——哪天两边分岔，翻译就写在这儿。
    [[nodiscard]] bool begin(const std::shared_ptr<const GMBCollector> &proto,
                             DoneFn<GMBCollector> done,
                             const std::shared_ptr<const DeviceLock> &lock) final
    {
        return this->start(proto, std::move(done), lock);
    }

    // 停机：族基的纯虚 stop 在此落地（final），实现就是机制层 Device::stop（它不是虚的，停机虚口只在族基）。
    void stop(const std::shared_ptr<const DeviceLock> &lock) final { Base::stop(lock); }

    // ── 设备页：DeviceBase 的三口在本族落地（final）──────────────────────────────
    // 图表：本族只有一张角度时间窗（**住族层**——两台云台交出的回显形状一样，放这里都自动有图）。
    // 怎么摆那一份 QML 也住族层：就一张图，铺满即可。
    [[nodiscard]] QList<QQuickItem *> chartItems() final { return {angleChart_.item()}; }
    [[nodiscard]] QUrl chartsQml() final { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/GimbalCharts.qml")); }

    // 分区是**族三块**：
    //   · 设备连接   —— 官邸给 URL（串口 / 网口，形制各异）
    //   · **状态与定位** —— 族层那一份，两台云台一字不差：实时角度 + 安装标定 + 前往云台系 +
    //     前往世界系 + 立即停止。**凡是每台云台都有的，都收在这里**（于是每台都自动有"前往世界角"）。
    //   · 设备控制   —— 官邸给 URL，只有**这台特有的**动作。
    [[nodiscard]] QList<QUrl> sectionUrls() final
    {
        return {connectionQml(), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/GimbalSection.qml")), controlQml()};
    }

    // 角度图的 QObject 面：状态展示那份 QML 接它的 appended 信号（实时角度与角度图同一条通路，
    // 不另开信道）。Q_OBJECT 不能模板化，故 Q_PROPERTY 那一行落在各官邸，读口在这儿写一次。
    [[nodiscard]] QObject *angleChartObj() { return &angleChart_; }

    // ── 界面要的两样：**输入框的初值** 与 **上下限** ──────────
    //   · **标定角**：值以 `mounting_`（WorldModel）的形式住族基——业务层要的本来就是它，不是三个
    //     double。界面自己拿着三个输入框的值，改完一次把三个递进 applyMounting；初值从 mounting_
    //     读回来（**界面模板由 C++ 交出，初值自然也该由 C++ 交**，用户定）。
    //   · **目标角**：**C++ 侧零存储**。它们是一次性动作的入参（填完点「前往」），按判据「页面
    //     重建后该不该还在 → 不该」，就住界面，点按钮时当实参递下来。
    // 上下限：云台两轴由官邸按协议从构造函数递进来（行程小解耦，族基不抄数）；
    // 世界两轴的范围口在族基（azimuthMin 等四口，任务页也用它们）。Q_PROPERTY 那几行落在各官邸——Q_OBJECT 不能模板化。
    [[nodiscard]] double mountAzimuth() const { return this->mounting().azimuth(); }
    [[nodiscard]] double mountElevation() const { return this->mounting().elevation(); }
    [[nodiscard]] double mountRoll() const { return this->mounting().roll(); }
    [[nodiscard]] double panMin() const noexcept { return panMin_; }
    [[nodiscard]] double panMax() const noexcept { return panMax_; }
    [[nodiscard]] double tiltMin() const noexcept { return tiltMin_; }
    [[nodiscard]] double tiltMax() const noexcept { return tiltMax_; }

    // ── 族级动作：**直发，不造斗、不拿锁、不等到位**（与设备页其余动作同规矩）──────────────
    // 验锁统一在机制层 `Device::send`（canEngage）：被任务占着一律拒并记日志。
    // 三口都是**非虚**的族级实现；**型号只填「怎么发」两个私有可变点**（NVI）。
    // Q_OBJECT 不能模板化，故各官邸各写一行转发槽把它们摆上 QML 的台面（本仓库既有形制）。
    void goGimbal(const double pan, const double tilt)
    {
        // 两个输入框合起来就是**一个目标位形**（空 = 这对角不构成合法位形），族层交下去的是位形对象。
        // **空的 optional 原样往下走**：判空归使用端（口径同 makeMoveCollector / collectorFor），
        // 解不出位形由官邸的 issueGoTo 拒发并记一条——本层不代客解引用。
        issueGoTo(PanTiltModel::at(pan, tilt), QStringLiteral("前往云台角（水平 %1°，俯仰 %2°）")
                                             .arg(pan, 0, 'f', 2)
                                             .arg(tilt, 0, 'f', 2));
    }

    void goWorld(const double azimuth, const double elevation)
    {
        const auto aim = WorldModel::at(azimuth, elevation);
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
                           .arg(azimuth, 0, 'f', 2)
                           .arg(elevation, 0, 'f', 2);
        // 读这只 optional 是为了**本层自己那句话**（实机复盘时"换算成了多少"最要紧），
        // 不是替官邸做发不发的决定——后者仍在官邸手里。
        if (pose)
            what += QStringLiteral(" → 云台（水平 %1°，俯仰 %2°）")
                        .arg(pose->pan(), 0, 'f', 2)
                        .arg(pose->tilt(), 0, 'f', 2);
        issueGoTo(pose, what);
    }

    // [主] "设定标定"：三个输入框构造 WorldModel → setMounting。空令牌 = 空闲时过、被任务占用时拒（验锁见 setMounting）。
    // **三个数一起进来，不拆成三个函数**（用户定）：标定是一件事，三个角是它的
    // 三个分量；拆开就得在某处把它们再凑齐，那个"某处"迟早会漏掉一个。
    void applyMounting(const double azimuth, const double elevation, const double roll)
    {
        const auto pose = WorldModel::at(azimuth, elevation, roll);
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
                             .arg(azimuth, 0, 'f', 2)
                             .arg(elevation, 0, 'f', 2)
                             .arg(roll, 0, 'f', 2));
    }

    void stopMotion() { issueStop(); }

private:

    // ── 常态灶：本层接管（用户定）──────────────────────────────────
    // [worker] 模板层 `onStream` 的族级落地，**final**：每一口上行都过，有没有 run 都照跑。
    // 型号只做一件事：`decodeStream` 把字节解成**实测位形**。本层拿它做两件事：
    //   · 投回主线程换世界角、画角度图（设备页的实时角度也取自那条通路）；
    //   · 返回给机制层喂斗（喂料类型 = GMBCollector::Feed = PanTiltModel）。
    //
    // **每一口都画、都喂，不设采样节拍**：判到位按"进容差圈后稳住多久"（GMBCollector），采样密度
    // 与结论无关。限频属于"这张图想看多细"，那是图的事（SeriesChart 每帧按像素列抽稀）；常态灶
    // 只负责把解出来的每一格都交出去。
    // **final 的代价**：官邸不能覆写常态灶；型号的额外解析（如 MCZT 的 BIT 报警日志）在 decodeStream 里做。
    [[nodiscard]] std::optional<PanTiltModel> onStream(const QByteArray &raw, const RxTime at) final
    {
        auto pose = decodeStream(raw);
        if (!pose)
            return std::nullopt;
        // **时间戳不在这里盖**：`at` 是 Handle 层交上来的到料时刻——网口是网卡驱动在收包回调里
        // 盖的章，串口是帧首那块料的时刻（在链路末端盖章会把内核缓冲、定时唤醒、线程调度的延迟
        // 全算进去，见 RxTime）。
        // 世界角换算要读 mounting_ [主]，故投回主线程再算。
        // 上下文对象 = 本设备（QObject）：设备先亡则排队中的调用随之作废，捕获裸 this 由此成立（receiver = 自身）。
        const double tSec = std::chrono::duration<double>(at.time_since_epoch()).count();

        // ── 显示投递：**不设任何节流**（用户定）────────────
        // **主线程的事件队列是共用的**——绘图投递与鼠标、键盘、界面刷新排在同一条队伍里。真有
        // 几秒的积压，点击、拖窗、滑块**全都会慢几秒**，那是藏不住的；实测操作完全跟手 ⇒ 这里
        // 没有积压可治（探针同向：队列滞后平均 0.0 ms、最大 2~11 ms）。
        // ⚠ 将来若真遇到主线程积压，**不要回来加节流**——那是在推送式驱动面上打补丁，且必丢数据。
        // 正解是**换驱动面：主线程改主动拉取**（worker 只更新缓冲，主线程按自己的节奏取），队列
        // 从此不承载数据，快慢自然解耦。
        QMetaObject::invokeMethod(
            this, [this, tSec, p = *pose] { plotAngles(tSec, p); }, Qt::QueuedConnection);
        return pose; // 同一格位形喂斗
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
    // 私有虚 = NVI 可变点（派生只实现、不调用）。返族级收集器份额：官邸把启动 / 停机指令、容差、
    // 驻留时长、时限交给 GMBCollector。
    // 注意形参是**云台位形**不是世界朝向——换算那一步由调用方经族基 gimbalOf 做完。越出本台行程同样返空份额。
    //
    // **形参带着 optional 那一格**（本仓铁律"代客解引用害人害己"）：空 = 解不出位形，
    // 此时**返空份额**——而后 `begin` 拒收 → 等待器整批判败 → 协程报失败，是响的。
    // 代价如实记：这一句守卫每台官邸各写一遍，而它表达的是**族级**不变量。换来的是调用点没有
    // `*`——传递端不替使用端做判空与解引用，那是禁令的原话。
    [[nodiscard]] virtual std::shared_ptr<GMBCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const = 0;

    // ── 型号可变点：族级那几个动作"怎么发"（NVI，私有）──────────────────────────────
    // 两台云台的报文形制差得远（Pelco-D 扩展命令 vs EB90 两轴定位帧），速度用哪个参数也各管各的，
    // 故族层只管"要去哪"，成帧与下发整个交给官邸。what = 记日志用的人话。
    //
    // **收 optional**（用户定）：上游拿到的本来就是 optional（PanTiltModel::at / gimbalOf），族层不替官邸
    // 解引用——**判空归使用端**，口径与同族的 makeMoveCollector / collectorFor 一致：空的原样往下走，
    // 失败路是响的（官邸拒发并记一条）。
    virtual void issueGoTo(const std::optional<PanTiltModel> &target, const QString &what) = 0;
    virtual void issueStop() = 0;

    // [主] 设备页的两个可变点（官邸填）：设备连接、设备控制两块分区，各交自己那份 .qml 的 URL。
    // 状态展示、安装标定、两组前往、停止都是族级的，本层自己交（见 sectionUrls 里的 GimbalSection.qml）。
    [[nodiscard]] virtual QUrl connectionQml() const = 0;
    [[nodiscard]] virtual QUrl controlQml() const = 0;

    // [主] 一个回显采样 → 换算世界角 → 交图。
    // 官邸交来的就是位形（decodeStream），世界角走族基 worldOf（正向）；换不出则记 NaN，曲线断开。
    void plotAngles(const double tSec, const PanTiltModel &pose)
    {
        constexpr double nan = std::numeric_limits<double>::quiet_NaN();
        const auto world = this->worldOf(pose);
        angleChart_.append(tSec, pose.pan(), pose.tilt(), world ? world->azimuth() : nan,
                           world ? world->elevation() : nan);
    }

    // [主] 角度时间窗图（值持有，无 parent；设备页挂上时借走、析构时摘还）。
    GMBAngleChart angleChart_;

    // 云台两轴行程：官邸按协议从构造函数递进来（族基不抄数），界面拿它当输入框上下限。
    const double panMin_;
    const double panMax_;
    const double tiltMin_;
    const double tiltMax_;

};
