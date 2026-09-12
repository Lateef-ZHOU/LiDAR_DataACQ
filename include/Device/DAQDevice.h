#pragma once
#include <QDateTime>
#include <optional>
#include <QString>
#include <memory>
#include <utility>
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / Device<H,C>
#include "Device/DAQCollector.h"          // 本族收集器标签（consume 的成品那一半）
#include "Device/GMBCollector.h"          // 云台族收集器（consume 的朝向那一半）
#include "Device/DeviceBase/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike

// ============================================================
// DAQDevice.h — **采集卡族**的两层，形制与 GMBDevice.h 逐条对仗（纯接口族基供擦除、模板族层
// 写一次样板、官邸继承族层）。族为何是**旁挂**而不串在设备链上、这么排付了哪两笔代价，见
// GMBDevice.h 头注，不重复。
//
// **族层值持有处理器**（2026-09-06 第二轮）：`ProcessorT` 是第三个模板口。两个官邸的
// onConsume 从前一字不差（都是 `processor_.submit(self, pose, save, dir, sync)`），那就是族级
// 样板该住的地方——同 moveTo / acquire 的判例。本层因此**持具体处理器型却零处理器知识**：
// 只知道它有个 submit（以 requires 子句钉住），至于它算什么、画什么、往哪儿落盘一概不问。
// 形制上与 `Device<>` 值持有 `HandleT handle_` 完全同构：模板层持具体型，知识归型号夹。
// **处理器 ctor 的形状是族级约定**：`(型号自有参数…, statusBar)`。本层把 statusBar 补在末位
// 自动传入（"处理器直收状态栏"是官邸模式早就立下的一条），型号只需交出自己那几个前置参数。
//
// **族口两条：acquire 下单、consume 消费**（2026-09-06）。收集器那一侧**没有**族基，与云台族
// 不对称——那不是漏写，是两族的消费拓扑本就不同：
//   · 云台的产物（实测作动量）**编排层要读**，故有 GMBCollector 供下行转型；
//   · 采集卡的产物（一帧谱）**官邸自己消费**，编排层只判成败、不取材。递到它手里的斗份额它
//     原样递回来（consume 的 self），一个字都不解，自然也就没有族级读口可立。
//
// **acquire 零参 / 落盘参数改走 consume**：下单只说"采一帧"。采集参数（曝光时长、卡的形状）
// 是型号自己的事——国实卡的 durationSec 是"雷达曝光多久再吐一张谱"，本该编进它的启动命令
// （功能预留，卡未实现）并据以算看门狗；国耀卡是常发流，压根没有曝光这个概念。故它落在
// HfnlDevice 的出生属性上，不上族级——"族口只装交集"的一个实例。而**落盘是消费侧的事，不是
// 采集侧的事**，save / sessionDir 遂从斗里搬到 consume 的形参上，两卡的收集器指示区随之只剩
// 自家那一件。
// ============================================================

// ── DAQDeviceBase：采集卡族的**契约**（纯接口，不继承任何东西 = 编排层的擦除口）。
//    只两口。它比 GMBDeviceBase 单薄，但仍要立：编排层的任务形状是"一台云台配一台卡"，那两个
//    槽位的**静态类型**就是两族的族基——族由槽位给出，不必在运行期问"你是哪族"（要是塞进一个
//    异构名单再靠标签或 dynamic_cast 反问，就是把编译期已知的事推到了运行期，还得多写"问错了
//    怎么办"）。
class DAQDeviceBase
{
public:
    // 本族的收集器基（`RunAwaiter<DAQDeviceBase>` 由此取账本的元素型——族基是非模板类，
    // 故这条别名就是等待器"存得下"的全部依据）。
    using CollectorBase = DAQCollector;

    // 交出 DeviceBase 面（族模板层一行实现）。**旁挂形制的必需口**，理由见 GMBDeviceBase。
    [[nodiscard]] virtual DeviceBase &device() noexcept = 0;

    // 下单 = **交出一只斗**（数据，不是行为）。落盘那几样是**消费侧**的事（见 consume），
    // 不进本口；卡的形状是官邸出生属性，也不进。本口只带**累积时间**。
    // 调用面 `co_await RunAwaiter{daq, daq.acquire(sec)}`。
    //
    // **累积时间为什么够格进族口**（2026-09-11 复议，推翻 2026-09-06 的"有一族成员填不出"）：
    // 两张卡都有这个概念，而且是同一件物理事——卡累积这么久再吐一张谱。当初判它填不出，是只
    // 看了国实卡把它编进 run、没看见国耀卡有 `CmdAccumulationTime = 0x01` 这条直发命令。
    // **落地形式两家不同，故收 optional 而不是收 int**：
    //   · 国实卡 —— per-run 参数，进斗（喂 timeoutMs，并预留给 buildStart）；
    //   · 国耀卡 —— 卡上的常设值，`sendParams` 发一条，不属于任何一次 run。
    //   给了就按各自的方式落实，不给就沿用各自当下的值。**"不给"不等于"不发启动命令"**——
    //   启动命令是触发这次采集的东西，累积时间将来是编**进**那条命令的一个字段，两者不互为条件。
    //
    // **不设默认实参**：默认实参按**静态类型**解析，而本口既经族基调（编排层）又经官邸调
    // （型号专属 UI）——基类给了默认、覆写方没给，拿官邸调就会"实参太少"。与其两处各写一遍再
    // 指望它们不漂移，不如让"我不指定"显式写成 `acquire({})`。
    [[nodiscard]] virtual std::shared_ptr<const DAQCollector> acquire(std::optional<int> accumSec) = 0;

    // 启动一只本族的斗（等待器在挂起成立后调）。返 false = 设备不收。形制与 GMBDeviceBase
    // 逐条对仗，理由见那边。
    [[nodiscard]] virtual bool begin(const std::shared_ptr<const DAQCollector> &proto,
                                     DoneFn<DAQCollector> done,
                                     const std::weak_ptr<const DeviceLock> &lock) = 0;

    // 停机 / 撤单：与 begin 同一笔账，形制逐条对仗 GMBDeviceBase::stop（见那边）。
    virtual void stop(const std::weak_ptr<const DeviceLock> &lock) = 0;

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

// ── DAQProcessorLike：**处理器的钉扣**（对仗 HandleLike / DAQCollectorLike）。
//    钉的是一句话：**它收得下本族那五件套**。
//
//    **为什么只能是 concept**：本族没有处理器基类可钉——`submit` 必须是信号（跨线程队列派发
//    到处理器 worker），而 moc 不支持模板信号，两家处理器遂无共同基类。契约无处可挂，只好由
//    钉扣承担（同当年 makeSelf 的处境，只是那一口后来找到了族基、这一口没有）。
//
//    **实参的值类别照抄调用点**（2026-09-12 更正）：`consume` 里递的是
//        submit(std::move(c), pose, save, sessionDir, sync)
//    ——只有第一件是右值（本层最后一次用它），`pose` 与 `sessionDir` 是 const 引用形参，递进去
//    是左值。从前这里四件全写成右值，两边今天都过得去只因信号按值收；一旦签名改成右值引用，
//    **钉扣照过、调用点编不过**。钉扣与它守的那句话必须是同一句，否则它守的是别的东西。
//
//    **它并不提前报错**（老注说"不必等到调用行"，那句不成立）：`consume` 是类模板的虚成员，
//    实例化本类时连体检查，与本钉扣同一处触发。它换来的是**诊断干净**与**契约写在明处**——
//    那两样本身值这几行。
template <typename P, typename C>
concept DAQProcessorLike =
    requires(P &p, std::shared_ptr<const C> self, const std::shared_ptr<const GMBCollector> &pose,
             const bool save, const QString &sessionDir, const bool sync) {
        p.submit(std::move(self), pose, save, sessionDir, sync);
    };

// ── DAQDevice<HandleT, CollectorT, ProcessorT>：采集卡族的**实现层**（模板 = 族级样板写一次）。
//    与 GMBDevice 同形：QObject 那条基写在前，族接口旁挂在后；`device()` 一行兑现，两条族口
//    在此 final 收管线，唯一的可变点 makeAcqCollector 私有虚下放型号。
//    处理器那一口由具名钉扣 DAQProcessorLike 管（见下）。
template <HandleLike HandleT, DAQCollectorLike CollectorT, DAQProcessorLike<CollectorT> ProcessorT>
// **机制层只认族基**（2026-09-12，形制与理由逐条同 GMBDevice，见那边的长注）。
// 注意：`consume` 里那次到具体斗型的转型**不受影响也不该消失**——它的源头是编排层递进来的
// 形参，而处理器要的就是自家型号的斗；且它真在拦事（多卡时"A 卡的斗递给 B 卡"是真会发生的）。
class DAQDevice : public Device<HandleT, DAQCollector>, public DAQDeviceBase
{
protected:
    using Base = Device<HandleT, DAQCollector>;

    // 处理器就地直构：型号只交自己那几个前置参数，statusBar 由本层补在末位（族级约定）。
    // parent 走处理器自己的默认值——它是值成员，所有权由声明给出，不需要父链。
    template <typename... Extra>
    explicit DAQDevice(const AppStatusBar &statusBar, QObject *parent, Extra &&...extra)
        : Base(statusBar, parent), processor_(std::forward<Extra>(extra)..., statusBar)
    {
    }

public:
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 处理器出借（挂载口）：**返具体型**，故 AppWindow 经 `hub.hfnl().processor()` 拿到的仍是
    // HfnlProcessor，六个图表照取不误。投帧不经此口——那是 consume 的事。
    [[nodiscard]] ProcessorT &processor() noexcept { return processor_; }

    // 族口落地（final + **公开**，理由同 GMBDevice::moveTo：族基上它就是公开契约，覆写降级成
    // 私有会按静态类型把拿具体官邸的调用点挡在门外）。
    [[nodiscard]] std::shared_ptr<const DAQCollector> acquire(std::optional<int> accumSec) final
    {
        return this->makeAcqCollector(accumSec); // 具体份额隐式上行成族份额
    }

    // （`order` 已随 GMBDevice::order 一并退役，理由见那边。）

    // 启动：份额原物直转机制层的 start（转型与判空都已不在本口，理由全文见 GMBDevice::begin）。
    [[nodiscard]] bool begin(const std::shared_ptr<const DAQCollector> &proto,
                             DoneFn<DAQCollector> done,
                             const std::weak_ptr<const DeviceLock> &lock) final
    {
        return this->start(proto, std::move(done), lock);
    }

    // 停机：族口直转机制层（同时覆写族基与 DeviceBase 两个同签名虚口，见 GMBDevice::stop）。
    void stop(const std::weak_ptr<const DeviceLock> &lock) final { Base::stop(lock); }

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
        // **投帧本身是族级不变量**：判齐即投自家处理器，两张卡一字不差，故无可变点可留。
        // submit 是 [任意线程入口] 信号（QueuedConnection 派发到处理器 worker），不阻塞本层。
        processor_.submit(std::move(c), pose, save, sessionDir, sync);
    }

private:
    // **型号唯一要填的一口**（私有虚 = NVI 可变点）：照自家出生属性（国实卡的 durationSec、
    // 国耀卡的 geo）造一只斗。返具体收集器型，故必须住在模板层。
    // **非 const**：型号在此不止是造斗——国耀卡要把累积时间作为常设值发下去（族口 acquire
    // 本就注明"下单不是只读动作"）。
    [[nodiscard]] virtual std::shared_ptr<CollectorT> makeAcqCollector(std::optional<int> accumSec) = 0;

    // 处理器（值成员：声明即所有权，与设备同生同死；断线重连期间图表与累积数据都在）。
    // 声明在派生类而非 Device<> 里，故销毁序是"处理器先亡、Handle 后亡"——与改造前一致
    // （从前它是官邸的成员），且本就无交互：worker 从不碰处理器，投帧只从主线程的 consume 来。
    ProcessorT processor_;
};
