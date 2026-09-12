#pragma once
#include <QDateTime>
#include <QMetaObject>
#include <QObject>
#include <QThread>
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
// **族层自带处理线程**（2026-09-12 第三轮，用户裁定）：`ProcessorT` 那个模板口与两个
// `XxxProcessor` 类一并退场。从前族层持一个具体处理器型、只知道它有个 submit；如今族层持的是
// **一条线程**，型号只填一个在那条线程上跑的虚口 `onFrame`。那个处理器类本就只有三件事——
// 一条线程、一组图表、一段型号算法——后两件是型号的，剩下一件是族级的，拆开即各归各位。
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

// ── DAQDevice<HandleT, CollectorT>：采集卡族的**实现层**（模板 = 族级样板写一次）。
//    与 GMBDevice 同形：QObject 那条基写在前，族接口旁挂在后；`device()` 一行兑现，两条族口
//    在此 final 收管线，唯一的可变点 makeAcqCollector 私有虚下放型号。
template <HandleLike HandleT, DAQCollectorLike CollectorT>
// **机制层只认族基**（2026-09-12，形制与理由逐条同 GMBDevice，见那边的长注）。
// 注意：`consume` 里那次到具体斗型的转型**不受影响也不该消失**——它的源头是编排层递进来的
// 形参，而处理器要的就是自家型号的斗；且它真在拦事（多卡时"A 卡的斗递给 B 卡"是真会发生的）。
class DAQDevice : public Device<HandleT, DAQCollector>, public DAQDeviceBase
{
protected:
    using Base = Device<HandleT, DAQCollector>;

    explicit DAQDevice(const AppStatusBar &statusBar, QObject *parent) : Base(statusBar, parent)
    {
        pump_.moveToThread(&worker_); // 投递靶子搬到工作线程上去
        worker_.start(); // QThread::run 的默认体就是 exec()，正是我们要的事件循环
    }

    // 兜底停机（真正该停的地方在官邸的析构里，见 stopWorker；本口只接住漏网的那一拍）。
    ~DAQDevice() override { stopWorker(); }

    // 停下工作线程；可反复调用（线程已停时 quit / wait 都是空动作）。
    //
    // **为什么留这一口而不是把 `worker_` 开成 protected**：它有三个调用者（本层兜底 + 两台官邸
    // 各一次），而更要紧的是——基类的 protected 只放 const 数据与只读原语，一个可变的线程成员
    // 摆在那儿就是把内政交给了派生（NVI 纪律）。本口另外还钉住一条顺序：`quit` 之后**必须**
    // `wait`，否则函数返回了线程还在跑。
    //
    // **官邸的析构必须把它当第一句调**，理由是析构序：`~官邸` 的函数体与它自己的成员销毁都发生
    // 在本层析构之前，而那期间对象的动态类型**仍是官邸**——此刻若有一拍投递到点，`onFrame` 会
    // 派发到官邸那一版，去碰它已经半死的成员（图表、累积环）。本层的析构再停就晚了。
    // 本层仍留一次兜底：执行到 `~DAQDevice` 时动态类型已退回本层，`onFrame` 派发到**本层那个空
    // 默认体**（已实测：基类析构期间虚调用派发到基类那一版），故那一段窗口本身是安全的——
    // 空默认不是省样板，是承重的（同 `Device::onStream` 的判例）。
    void stopWorker() noexcept
    {
        worker_.quit();
        worker_.wait();
    }

public:
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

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
        // **投帧本身是族级不变量**：判齐即投自家线程，两张卡一字不差，故无可变点可留。
        pump_.post(std::move(c), pose, save, sessionDir, sync); // 队列投递，本口不阻塞
    }

private:
    // **型号唯一要填的一口**（私有虚 = NVI 可变点）：照自家出生属性（国实卡的 durationSec、
    // 国耀卡的 geo）造一只斗。返具体收集器型，故必须住在模板层。
    // **非 const**：型号在此不止是造斗——国耀卡要把累积时间作为常设值发下去（族口 acquire
    // 本就注明"下单不是只读动作"）。
    [[nodiscard]] virtual std::shared_ptr<CollectorT> makeAcqCollector(std::optional<int> accumSec) = 0;

    // **型号的处理口**：[工作线程] 收齐一帧之后该算什么、画什么、往哪儿落盘。
    // 形参五件与 consume 逐条对仗（斗 / 同束云台斗 / 落盘开关 / 会话目录 / 同步位）。
    //
    // **非纯虚，空默认体——这一条是承重的**：本层的线程在官邸那部分之后才停，那个窗口里投递
    // 到点就会派发到本层这一版。纯虚在此是 purecall 崩溃，空默认是一次安静的空动作。
    // （同 `Device::onStream` 的判例。另一半窗口——官邸自己析构那一段——由官邸调 `stopWorker`
    //  兜住，见那边。）
    virtual void onFrame(const std::shared_ptr<const CollectorT> & /*self*/,
                         const std::shared_ptr<const GMBCollector> & /*pose*/, bool /*save*/,
                         const QString & /*sessionDir*/, bool /*sync*/)
    {
    }

    // ── FramePump：住在工作线程上的**投递口** ───────────────────────────────────
    // 它是队列投递绕不开的那个"住在目标线程上的 QObject 收件人"。
    //
    // **为什么不让 QThread 自己当锚**（`moveToThread(this)`，2026-09-12 试过又撤回）：那句实测
    // 能跑、也不死锁——遥控器的"亲和性"只是一个字段，说的是"我的排队事件由哪个循环投递"，里面
    // 没有环也没有锁。但它在概念上是反的：**QThread 对象是线程的控制器，不可能住在它自己控制
    // 的那条线程里**（用户裁定）。框架就是要一个独立的 QObject，那就给它一个。
    // 附带也躲开了那条真暗礁：亲和性一搬，`finished()` 的队列连接会被投进一个已经结束的事件
    // 循环、永不执行，`connect(&thr, &QThread::finished, &thr, &QObject::deleteLater)` 这类惯用
    // 法就此失效。
    //
    // **它不是薄封装**：投递这件事本来就得有人做，而"做这件事"正是本类存在的全部理由——
    // 锚点与投递口是同一个东西，拆成"一个空 QObject + 一个单用户的 post 函数"才是薄封装。
    class FramePump final : public QObject
    {
    public:
        explicit FramePump(DAQDevice &owner) : owner_(owner) {}

        // [主] 投一帧给工作线程。**lambda 全工程只此一处**：队列投递带参数就必须有一个把参数
        // 拎着走的可调用体，这是 Qt 的机制，不是选择；能选的只是把它写在哪儿——写在这里，
        // `consume` 那一侧遂是一行。
        // 份额与字符串按值进闭包，跨线程保活；到点时已在工作线程上。
        void post(std::shared_ptr<const CollectorT> self, std::shared_ptr<const GMBCollector> pose,
                  const bool save, QString sessionDir, const bool sync)
        {
            QMetaObject::invokeMethod(
                this,
                [this, self = std::move(self), pose = std::move(pose), save,
                 sessionDir = std::move(sessionDir), sync]
                { owner_.onFrame(self, pose, save, sessionDir, sync); },
                Qt::QueuedConnection);
        }

    private:
        DAQDevice &owner_; // 嵌套类够得着外围类的私有口（onFrame）
    };

    // **声明序不要紧**：停机由 `stopWorker()` 显式做、不靠销毁序——那与 `Device::handle_` 的
    // 形制不同，因为这条线程要停在**官邸**析构之前，而销毁序给不出那么早的时机。
    FramePump pump_{*this};
    QThread worker_;
};
