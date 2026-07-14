#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>
#include <QByteArray>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include "Device/HandleBase.h"
#include "Device/CollectorBase.h" // CollectorBase / FramePtr（收集器契约）

// ============================================================
// DeviceLock — 模块级排他令牌（纯回调令牌，非 QObject）+ 断联取消汇合点
//
// 没有任何按设备区分的状态——单一类型即可。每次 run 由协程内的 Locker 现场 new 一把
// （非持久复用），名下多台设备的弱引用都指向同一把（单轴 = GMB + DAQ + sleep 共享）。
// 锁的唯一强引用在 Locker，设备 / promise 皆 weak 观测——与 Device 之于 Task 对称：
// 协程出口 ~Locker 释放，锁随之死，所有 weak 过期。
//
// 取消两条触发分两条路（不再都汇到锁）：
//   · 设备断联 → 对应设备 handleConnChanged 经 device.lock_（weak）→ requestCancel
//                → 登记在锁上的 promise.cancel（锁是断联→协程的唯一桥）。
//   · 手动 stop → RUNManager 持 DeviceCoro，直接 DeviceCoro::cancel → promise.cancel，
//                不经锁（锁已是协程私有，RUNManager 够不到也不需要）。
//
// 走单槽 lambda（类型擦除 std::function，捕获一个 promise 指针走 SBO 零分配——原 C 风格
// fn_+who_ 双槽已随"C 回调只留给 C API 强制处"清理）而非 Qt 信号：跨线程那跳由上游
// connectionChanged 的 AutoConnection 负责，requestCancel 触发时已在主线程；协程线性，
// 至多一个登记。仍是 identity 令牌：禁拷贝，object identity 即权限。
// ============================================================
class DeviceLock
{
public:
    DeviceLock() = default;
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;

    // [主] 协程 promise 登记取消回调（单槽，每次挂起重登记幂等——同一 promise 的同款闭包，
    //   见 DeviceCoro.h enterAwait）。锁是 per-run 的（Locker 现场 new、随协程出口而亡），
    //   没有"复用旧锁、旧登记拖到下一 run"的问题：锁亡即连同 onCancel_ 一起消失，
    //   requestCancel 不会打进已死 promise。
    void registerSuspend(std::function<void()> onCancel) noexcept
    {
        onCancel_ = std::move(onCancel);
    }

    // [主] 唤醒当前挂起的协程（若有）取消。断联触发（设备经 lock_ 调）。没人登记
    //      （裸路径 / 无挂起协程）时空触发，无害。
    void requestCancel() noexcept
    {
        if (onCancel_)
            onCancel_();
    }

private:
    std::function<void()> onCancel_; // 协程 promise 的取消入口（[this]{cancel();}，单指针捕获）
};

using DeviceLockPtr = std::shared_ptr<DeviceLock>;

// ============================================================
// DeviceBase — 设备非模板基类：锁层骨架（NVI）+ identity 鉴权
//
// 把"不碰模板"的锁 / 取消职责收成一条直线基类——取代旧的 ICancellable 旁支 +
// 独立的 DeviceManager 层。加锁 / 放锁 / 取消的逻辑（lockMatches 判定 + lock_
// 增删）是模板无关的，落在这；唯独触及设备模板的两件事——"是否已连"与"停当前
// 任务"——以虚钩子（私有 deviceIsOpen / 公开纯虚 cancel）下放给模板层 Device<H,T>
// 实现（覆写可留私有——访问控制只管调用不管覆写）。tryLock / releaseLock 有真骨架故
// 保持公开非虚；cancel 原是纯转发皮，已按"纯皮不留"修正案直接公开纯虚。
//
// ── NVI 纪律（全栈基类统一）──：protected 域只放 const 数据（statusBar_）；锁谓词与 lock_
// 全私有，以 friend 白名单仅授权框架中层 Device<H,T>（friend 不随继承传递——具体设备摸不到）。
//
// 协程 promise 持一个 DeviceBase*（"当前正在跑的设备"），断联 / 手动 stop 时
// dev->cancel()（无锁，公开纯虚直分派到模板层私有 override 的 finishRun(nullptr)）。
//
// QObject：本基类即承载 QObject，使 QObject ← DeviceBase ← Device<H,T> 成一条直线
// （Device 的 invokeMethod / connect 都靠它）。本层无自有 signals/slots，不需 Q_OBJECT。
//
// 鉴权——对外只有两种口径，共用锁谓词 lockMatches(p)=空闲 OR 锁匹配：
//   ① 严格（tryLock / submitRun）= lockMatches + 设备已连(deviceIsOpen)
//   ② 宽松（release / cancel）     = lockMatches（不查 isOpen，断联清理也要能跑）
//   · 空闲时任何锁（含 null）都过 lockMatches —— release/cancel 是 no-op，无害。
//   · 设备被 A 占用时 B（或 null）过不了 —— 跨模块 kill 天然失效。
//
// 锁层 / 任务层各走"清状态 + 通知"两段，结构对称（不再内联耦合）：
//   · finishRun = clearRun（清运行态+摘恢复器）+ onDone（带收集器唤醒）。
//   · releaseLock = clearLock（清锁态）+ Lock.requestCancel（带取消唤醒）。
//   releaseLock 不再内联 stopCurrent/finishRun——当年那条"finishRun→…→releaseLock→
//   stopCurrent→finishRun"内联递归链不存在了；现在 requestCancel 绕回 promise.cancel
//   由其 exchange 截断成 no-op，环最多转一圈（见 DeviceCoro promise.cancel）。
// ============================================================
template <typename HandleT, typename CollectorT, typename MetaT> class Device; // 前向声明：friend 白名单用

class DeviceBase : public QObject
{
public:
    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar) {}

    // 加锁（严格口径：lockMatches + 设备已连）。实现见类外。
    [[nodiscard]] bool tryLock(const DeviceLockPtr &lock);

    // 归还锁（三段式，与 finishRun 对称）。实现见类外。
    void releaseLock(const DeviceLockPtr &lock) noexcept;

    // 取消正在等待的协程（公开纯虚，无皮——纯转发皮已废；Device<H,T> 私有 override 成
    // finishRun(nullptr)，调用方持 DeviceBase*，访问控制只看静态类型，私有 override 不挡道）。
    virtual void cancel() noexcept = 0;

    // （成果的处理/保存链路在模板层 Device<H,C,M>：finishRun 摘出 meta 后经私有虚
    //   consumeData 自动派发子类管线——协程零投帧动作。）

protected:
    // 唯一 protected 成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

private:
    // 框架中层白名单：锁谓词 / lock_ 仅 Device<H,C,M> 可触（friend 不随继承传递——具体设备摸不到）。
    template <typename H, typename C, typename M> friend class Device;

    // ── 私有虚可变点：由模板层 Device<H,T> 实现 ──
    [[nodiscard]] virtual bool deviceIsOpen() const noexcept = 0; // → handle().isOpen()

    // 锁谓词：自身未加锁（空闲）或锁匹配。release / cancel 直接用。
    [[nodiscard]] bool lockMatches(const DeviceLockPtr &p) const noexcept
    {
        return lock_.expired() || lock_.lock() == p;
    }
    // 严格谓词：锁验证 + 设备已连。tryLock 与中层 submitRun 用。
    [[nodiscard]] bool canEngage(const DeviceLockPtr &p) const noexcept
    {
        return lockMatches(p) && deviceIsOpen();
    }

    std::weak_ptr<DeviceLock> lock_; // 本设备的弱锁（identity 鉴权；绝不对外泄露）
};

// ============================================================
// DeviceBase — inline 实现
// ============================================================

// 加锁 ── 严格口径：canEngage（lockMatches + deviceIsOpen）通过则持有锁。
// 失败（设备被他人占用 / 未连接）即返 false，不改变状态。
inline bool DeviceBase::tryLock(const DeviceLockPtr &lock)
{
    if (!canEngage(lock))
        return false;
    lock_ = lock;
    return true;
}

// 归还锁 ── 三段式，与 Device<H,C,M>::finishRun 对称（clearRun + onDone ↔
// clearLock + Lock.requestCancel）：
//   ① 宽松口径 lockMatches 校验（不查 isOpen——断联清理也要能跑）；
//   ② clearLock —— lock_.reset() 清本设备锁态；
//   ③ 经锁 requestCancel 通知（对称于 Task.deliver 唤醒协程）。
//
// 两个调用方各取所需：
//   · ~Locker（协程出口）：协程已被唤醒/取消，requestCancel 绕回 promise.cancel
//     被其 exchange 截断 → no-op，环不递归。
//   · handleConnChanged（断联·无 task 分支）：本设备空持锁、协程挂在本模块别处，
//     requestCancel 是真实的跨设备唤醒（对称于 Task 分支的 deliver）。
//
// force-destroy 安全：requestCancel 会 resume，若 ~Locker 嵌在 h.destroy() 里即 UB；
// 故 ~DeviceCoro 先 cancel-到-co_return 再 h.destroy()，保证 ~Locker 不在 destroy 栈内跑。
// lock 为空 → 跳过 requestCancel（防御）。
inline void DeviceBase::releaseLock(const DeviceLockPtr &lock) noexcept
{
    if (!lockMatches(lock))
        return;
    lock_.reset();              // clearLock：清本设备锁态
    if (lock)
        lock->requestCancel();  // 经锁通知（对称于 Task.deliver）
}

// ============================================================
// Device<HandleT, CollectorT, MetaT> — 设备模板层：状态机 + 下发运行（旧 DeviceBase + DeviceManager 合并）
//
// ── 一次运行 = shared<const MetaT>（唯一事实源）+ 主动知识随行 + one-shot 恢复器（原
//    RunState 已拆散："meta + 回调"再包一层就是变相的 Task——用户 2026-07-07 抓出后处决）──
//   · meta 以 **shared_ptr<const MetaT>** 接收：Awaiter 持唯一 shared（存活信号），本层
//     cachedMeta_ 只 weak 观测——Awaiter 亡则 weak 过期，promote 失败即静默丢弃，机制上
//     不碰已亡协程。**主动知识（启动/停机命令、看门狗）整体上交协程层**（响应器统一
//     2026-07-14：裁决器拒绝主动发指令，宿主状态机同守——Hook 已死）：命令由 RunAwaiter
//     从公开 build 口现场衍生随 submitRun 递回（commands 即发即弃、stopCommands 落地到
//     取消路径），看门狗 QTimer 自持在 awaiter（超时打公开口 timeout()——交付半填，协程
//     判 isComplete 区分超时/取消，重试权归协程体）；收集器仍是 meta 的现场衍生物
//     （唯一私有虚 makeCollector——判齐逻辑的载体，状态机自用）。
//   · 恢复器 onDone_ 是**单槽成员**（[仅主]：submitRun 装、clearRun 摘出即清）——RunAwaiter
//     就地成形的类型擦除 lambda（捕获等待器与续体），且自带 **one-shot 半程特效**：闭包内
//     执行一次 h.resume 即 exchange 丢弃 h，幂等是闭包自身性质，不依赖调用方纪律（设备侧
//     clearRun 的 exchange 摘出是第二道，双保险）。恢复逻辑走不出机制层。
//
// ── 线程纪律（严格遵守）──────────────────────────────
//   · 主线程函数 / 成员：仅主线程使用       — 标记 [主]
//   · worker 线程函数 / 成员：仅 worker 线程 — 标记 [worker]
//
// ── 线程通信非对称 ─────────────────────────────────────
//   worker → 主：invokeMethod（主是 Qt 事件循环，随便投）
//   主 → worker：atomic<shared_ptr<CollectorT>>（worker 是 pcap_loop / 阻塞 read / cv 等待，
//                一律无事件循环，只能靠原子上/下架收集器改变流水线行为）
//   推论：**收集器本身即状态**（有无=是否 idle）——收集过程的多态嫁接在 Collector 自身，
//        最符合第一性原理；原 atomic<FeedFn> 三态（nullptr/initFn/accumulateFn）的函数多态
//        整体消亡：init 相位存在的唯一理由是"创建要 meta 而 meta 在主线程"，创建权收回
//        主线程（startRun 手里就攥着 meta，当场 makeCollector 上架）后相位无物可指。数据寿命由 shared_ptr 自理：worker load 出局部强引用，喂入期间
//        主线程换/清架子也保活到本包 ret（当年选函数指针正是因为裸数据做不到这点——
//        refcount 就是那笔"续命账"，现在明码标价付掉）。代价=每包一次自旋锁（MSVC
//        atomic<shared_ptr> 非 lock-free）+ refcount ±1，store 一个 run 仅数次、竞争趋零，
//        纳秒级 vs 每包 memcpy 微秒级——测不出。collector_ 主建 worker 喂：上架后主线程
//        不再解引用（纪律；timeout 的 exchange 只 move 指针交付、不解引用，合规）；
//        cachedMeta_ / onDone_ / stopCommands_ 全 [仅主]，worker 不可及。
//
// ── 数据流（两态：collector_ 空=idle / 非空=收集中；本层 onData_ = Device 侧 RX 裁决执行
//    站点，与 HandleBase::run 的 sink 站点同构——响应器统一）────────────────
//   主线程 startRun → makeCollector(*meta) 新鲜容器原子上架 + 发 awaiter 递回的启动命令
//   worker 拿到包 → onData_ 先经私有虚 parseData 解语义（Serial 折应答帧成角度快照；默认
//   占位空产出）→ load 收集器（空=idle 丢包，stop 路径 clearRun 亦下架）→ feed(raw, data)
//   双流喂入（一次调用链内 raw 全程存活，两个句柄一并递到消费点，收集器自选消费流）→
//   执行裁决：down 经 handle_.send 应答（现役恒空）；exit（判齐）当场下架（后续包立即
//   静默）+ invokeMethod hop 回主线程 finishRun；up 恒空不接线（语义层即终点）
//   finishRun (主) → clearRun（清 meta 观测 + 下架 + 摘出恢复器与停机命令）→ onDone → consumeData
//   看门狗超时（awaiter 的 QTimer → 公开口 timeout()）→ 在架判据 + 半填交付，协程重试权自持
//
// ── 上抛通道（两路完全独立）─────────────────────────────
//   · 运行成果 → 走 one-shot 恢复器：Awaiter 提交时装入单槽 onDone_，finishRun 经 clearRun
//                摘出后调——恢复器向等待器提交数据并恢复协程（用一次即丢弃续体）。
//   · 设备断联 → 走 Handle 的 Qt 信号 connectionChanged：handleConnChanged 智能择一
//                ——有在飞 run 走 run 入口（clearRun 摘出恢复器 + 调 null）、否则经 weak 锁
//                requestCancel 唤醒挂在本模块别处的协程（详见该函数）。
//
// ── 基类虚钩子 ──：实现 DeviceBase 的私有虚 deviceIsOpen 与公开纯虚 cancel，让非模板的
//   锁骨架够到本层 —— tryLock/submitRun 经 deviceIsOpen 看 handle().isOpen；
//   cancel 私有 override 走 finishRun。releaseLock 纯还锁，不碰任务层。
// ============================================================
template <typename HandleT, typename CollectorT, typename MetaT>
class Device : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using CollectorType = CollectorT; // 给 RunAwaiter 反查收集器类型
    using MetaType = MetaT;           // 给 RunAwaiter 反查运行参数类型（一次运行的唯一事实源）
    // 恢复器形状（RunAwaiter 就地成形 one-shot lambda 装入）：收集器进、协程醒。
    // 载荷 shared<const>：成果由数据链路钩子 consumeData（子类管线）与协程**共享**——
    // 帧视图经 CollectorBase::frameOf aliasing 与收集器共寿，谁后释放都安全。
    using DoneFn = std::function<void(std::shared_ptr<const CollectorT>)>;

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, onData_)
    {
        // Handle 连接变更 → 本层处理；AutoConnection 跨线程自动 queued。
        //（看门狗 QTimer 已随主动知识上交住进 RunAwaiter——本层零定时器。）
        connect(&handle_, &HandleT::connectionChanged, this, &Device::handleConnChanged);
    }

    ~Device() override
    {
        // ① 先停 handle 的 I/O worker 并 join（幂等：stopRequested_ + breakLoop + wait）。
        //    必须在任何成员析构之前 join：否则仍在跑的 worker 线程可能回调 onData_，
        //    访问已析构的 collector_，或对半毁对象做虚调用 parseData（UAF）。
        //    join 之后再无 worker 回调，下面的 finishRun 与成员析构都在单线程语境下安全。
        handle_.disconnectFromDevice();
        // ② 兜底停机：releaseLock 已与停机解耦，故"任务在飞时强销协程"（唯一路径
        // 是 ~RUNManager：协程成员先于设备析构，coro-teardown 只 reset 锁、不再停
        // 设备）遗留的运行态在此收口——finishRun(nullptr) 经 clearRun 下架收集器静默
        // worker、清 meta 观测、摘出停机命令照发。空闲设备调它是 no-op（摘出物皆空）。
        // 体内调时具体设备已先析构，动态类型是 Device<H,T>，finishRun 是本层私有实体
        // 函数（非虚），安全——且停机命令已是数据成员（awaiter 递回落地），无需虚调用
        // 官邸：半毁对象上照发保真（原 buildStopCommand 虚调用在此会退化到基类默认空）。
        finishRun(nullptr);
    }

    // Handle 访问 —— 外部拿 const ref 即可调全套：handle().connectToDevice(p) /
    // .disconnectFromDevice() / .send(d)（Handle 对应方法都是 const）。
    [[nodiscard]] const HandleT &handle() const { return handle_; }

    // ── 下发运行 ── 严格口径：canEngage（lockMatches + isOpen；lock 为空即裸路径）。
    // 调用方 = RunAwaiter（机制层调用面）：meta 以 shared<const> 提交（Awaiter 持唯一
    // shared，本层只 weak 观测——存活信号）+ **主动知识随行**（响应器统一 2026-07-14：三虚
    // Hook 已死——commands / stopCommands 由 awaiter 从下方公开 build 口现场衍生传入；
    // commands 即发即弃不落地，stopCommands 落地到取消路径——主动知识唯一落地项：取消时
    // awaiter 已不在场）+ one-shot 恢复器装入单槽。
    [[nodiscard]] bool submitRun(std::shared_ptr<const MetaT> meta, const QList<QByteArray> &commands,
                                 QList<QByteArray> stopCommands, DoneFn onDone, const DeviceLockPtr &lock)
    {
        if (!canEngage(lock))
            return false;
        return startRun(std::move(meta), commands, std::move(stopCommands), std::move(onDone));
    }

    // [主] 看门狗超时入口（调用方 = RunAwaiter 的 QTimer——看门狗随主动知识上交协程层，
    // 本层零定时器）：容器还在架才算数（exchange 摘架）——判齐/取消已下架时迟到的 fire 是
    // no-op，幂等自证。交付**半填容器**（非空、!isComplete()）：协程借 isComplete 区分超时
    // （半填——可重试）与取消（null——应退出）；半填不入管线（consumeData 消费端判齐拒收）。
    // 与 worker 正喂包的赛跑：worker 局部强引用保活本包；其判齐 hop 迟到时本函数已摘架、
    // clearRun 已摘空——one-shot 恢复器 + 摘出物皆空，二次 finishRun 无害。
    void timeout()
    {
        if (auto c = collector_.exchange(nullptr))
            finishRun(std::move(c));
    }

    // ── 主动知识公开口（响应器统一：Hook 已死——本状态机体内对下三口**零调用**，唯一消费者
    //    = RunAwaiter，构造期从唯一事实源 meta 现场衍生并经 submitRun 递回 / 自持看门狗；
    //    虚 = 族基通路 [协程持族基引用，实现在官邸]；纯函数纪律不变：同 meta 同输出）──
    // 一次运行的启动命令（awaiter 递回 submitRun，即发即弃）。
    [[nodiscard]] virtual QList<QByteArray> buildCommands(const MetaT &meta) const = 0;
    // 完成看门狗时长 ms（awaiter 自持 QTimer——超时打上方 timeout()）。
    [[nodiscard]] virtual int expectedDurationMs(const MetaT &meta) const = 0;
    // 设备级中止命令（awaiter 递回 submitRun 落地，取消路径 finishRun 发它；默认无——DAQ 无
    // abort 协议）。"如何停这台设备"是设备自身属性，不随 run 走（故无 meta 形参）。
    [[nodiscard]] virtual QList<QByteArray> buildStopCommand() const { return {}; }

    // （成果的处理/保存：finishRun 摘出 meta 后经私有虚 consumeData 自动派发子类管线，
    //   见下方私有域——协程与编排层对投帧零认知。）

private:
    // ── 基类私有虚的实现（NVI 可变点；锁骨架经此够到模板层。覆写私有虚合法）──
    void cancel() noexcept override { finishRun(nullptr); }
    [[nodiscard]] bool deviceIsOpen() const noexcept override { return handle_.isOpen(); }

    // ════════════════════════════════════════════════════════════
    // 状态机入口                              [主]
    //
    // 同一时刻只有一个 run 在飞（单调度）。startRun 在 run 正在飞时调，旧 run 的半填
    // 收集器会被静默丢弃。双重 isOpen 检查（submitRun 入口 canEngage 已过一道，这里
    // 设备层兜底）：避免鉴权通过、设备已断联的窗口。
    // 一次性动作（原 onResendTimeout 的"重发"半边已随看门狗上交消亡——超时重试 = 协程
    // 唤醒后重新发起全新 run，新容器新命令天然成立）：装状态 + 新鲜容器上架 + 发命令。
    // ════════════════════════════════════════════════════════════
    [[nodiscard]] bool startRun(std::shared_ptr<const MetaT> meta, const QList<QByteArray> &commands,
                                QList<QByteArray> stopCommands, DoneFn onDone)
    {
        if (!meta)
        {
            statusBar_.showMessage("运行参数为空，无法启动");
            return false;
        }
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法启动运行计划");
            return false;
        }
        cachedMeta_ = meta;
        onDone_ = std::move(onDone);
        stopCommands_ = std::move(stopCommands);
        collector_.store(makeCollector(*meta)); // 新鲜容器上架即换态（唯一事实源现场衍生）
        handle_.send(commands);                 // 启动命令（awaiter 衍生传入——即发即弃）
        return true;
    }

    // [主] 本轮 run 收尾——两段式：① clearRun 清自身状态机并摘出 {meta, 恢复器}；
    //   ② 成果先过数据链路钩子 consumeData（meta 摘出后仍发光发热：子类的处理/保存管线
    //   由它打通），再经恢复器闪回协程（one-shot lambda 同步 resume）。
    //
    // 调用路径：worker 闭包满包 → finishRun(collector) 自然完成；其余
    //   （handleConnChanged 断联 / cancel 外部取消 / ~Device 兜底）→ finishRun(nullptr)。
    //   releaseLock 不再进这条路——锁层与停机已解耦。
    //
    // 为何拆两段（关键）：恢复器同步 resume，DAQ 测试这类循环协程会在 resume 里
    //   立刻 co_await 下一个 run → 同设备 startRun 重建 cachedMeta_/onDone_/collector_/timer。
    //   若清状态与 fire 同处一函数，正确性就只能靠"清在前、fire 在最后一句"的纪律
    //   护着（fire 后再碰任何成员都会损坏 resume 期间重建的新状态）。拆出 clearRun：
    //   它一手包办全部成员清理、返回摘出物；finishRun 之后手里只剩局部量，
    //   只消费它们——"清在前"成结构事实（clearRun 已返回）、"fire 不碰成员"成结构事实
    //   （够不到 this）。纪律 → 机制。
    //
    //   · collector == nullptr（取消/断联）推摘出的 stopCommands（awaiter 衍生、submitRun
    //     落地的设备级中止命令——数据成员非虚调用：~Device 兜底路径上具体设备已半毁，原
    //     buildStopCommand 虚调用会退化到基类默认空丢失官邸停机词汇，数据化后摘出照发，
    //     停机命令保真——主动知识上交的意外红利）。
    //   · **先 onDone 后 consumeData**（用户定序）：onDone 同步 resume 协程，跑到下一次
    //     co_await 挂起才返回——协程先把下一段任务发出去（如云台指令上线），重活
    //     consumeData（管线投递）趁挂起期间做，提高事件循环效率。resume 期间同设备
    //     startRun 重建的是状态机成员，consumeData 只碰子类管线成员（私有状态机对子类
    //     不可见，访问控制保证），两者不相扰。
    //   · consumeData **不判空直传指针**（用户原则：由最终解引用者判空，传一次判一次
    //     效率极低；超时半填同理——消费端判 isComplete 拒收）；两个消费者共享成果、互不
    //     知晓；恢复器 one-shot，谁重复调都幂等。
    void finishRun(std::shared_ptr<const CollectorT> result)
    {
        auto [meta, onDone, stopCommands] = clearRun();
        if (!result)
            handle_.send(stopCommands); // 摘出的中止命令数据（取消/断联路径；空表 = 无 abort 协议，逐帧皮零次循环 no-op）
        if (onDone)
            onDone(result);
        consumeData(result, meta); // 数据链路钩子：帧 + meta 指针原样交子类管线
    }

    // [主] 停状态机并摘出 {meta, 恢复器, 停机命令}：promote cachedMeta_（meta 交 finishRun
    //   的数据链路继续发光发热——处理/保存都以它为出处）、清观测、收集器下架（=回 idle，
    //   worker 下一包 load 到空即丢；正喂着的那包由 worker 局部强引用保活到 ret）、exchange
    //   摘出 onDone_ 与 stopCommands_（成员即清空）。返回后设备已彻底 idle——后续 resume 里
    //   同设备 startRun 写入的全新状态，本调用链不会再碰（手里只剩返回的局部量）。
    //   幂等：连续调用安全（reset / store(nullptr) / exchange 都幂等，第二次返回空组）。
    //   "有 run 在飞"的真值 = 摘出的恢复器非空。（看门狗 timer 已随主动知识上交 awaiter——
    //   本层无表可停；awaiter 的 timer 随其 resume 后析构自停，迟到 fire 由 timeout() 的
    //   在架判据兜底。）
    //   [[nodiscard]]：摘出的恢复器必须被调用，否则协程永远挂起——禁止悄悄丢弃。
    [[nodiscard]] std::tuple<std::shared_ptr<const MetaT>, DoneFn, QList<QByteArray>> clearRun()
    {
        auto meta = cachedMeta_.lock(); // 先 promote 后清——摘出的 meta 供数据链路消费
        cachedMeta_.reset();
        collector_.store(nullptr);
        return {std::move(meta), std::exchange(onDone_, nullptr), std::exchange(stopCommands_, {})};
    }

    // [主] Handle::connectionChanged 处理（AutoConnection 已 queued 到主线程，是一次
    //   全新事件回调，不在 co_return / destroy 栈里，可安全 resume）。断开时按
    //   "有 run 选 run 入口 / 没 run 选 Lock 入口 / 都没有不动"智能择一：
    //     · 本设备有在飞 run → 协程正挂在本设备：clearRun 摘出恢复器后调 null
    //       唤醒它走向取消。不补发 stop——设备已断，send 必失败。
    //     · 本设备无 run 但持模块锁 → 协程挂在本模块的别的设备：releaseLock 清本设备
    //       锁态 + 经锁 requestCancel 唤醒它，由它去 cancel 那台在跑的设备（断联连坐）。
    //     · 既无 run 又无锁 → 本设备与任何协程无关，no-op。
    //   两入口对称择一：run 入口 = clearRun + onDone；Lock 入口 = releaseLock
    //   （= clearLock + Lock.requestCancel）。不再裸调 requestCancel——清状态那半交给
    //   releaseLock，与 run 侧"清 + 通知"同构。
    //   重连不上抛——已连成功无"上层应立刻响应"语义。
    void handleConnChanged(bool connected)
    {
        if (connected)
            return;
        if (auto [meta, onDone, stopCommands] = clearRun(); onDone)
            onDone(nullptr); // 不补发 stopCommands——设备已断，send 必失败（摘出即弃）
        else if (auto l = lock_.lock())
            releaseLock(l);
    }

    // [worker] 私有虚可变点：设备数据流的**语义解析**（每包必经，独立于任务存活）。信封
    //   （成帧/校验）归 Handle 政策层（通路重划后成帧 sink 在 SerialHandle），字节到设备
    //   这层才有语义——官邸 SqafDevice 折应答帧成角度滑窗快照（顺带刷状态栏实时角度）。**产出与 raw 双流并递**进收集器
    //   （feed(raw, data)，用哪个收集器自选）：值返回是拷贝不是转发（虚多态与模板转发互斥，
    //   变换者的存在又封死引用返回），但一次调用链内 raw 全程存活——原件句柄不因中转丢失，
    //   直接一并递到消费点。默认实现即"无语义产出"占位（Pcap/Sleep 收集器直吃 raw，
    //   连透传那次 refcount 都省了——返回 null 实例零成本），不再是透传。
    //   与 TX 侧对望：传输协议只管信封，词汇/语义归设备（官邸）。
    [[nodiscard]] virtual QByteArray parseData(const QByteArray & /*raw*/) { return {}; }

    // ── 唯一私有虚工厂（原"三私有虚"的另两口 buildCommands / expectedDurationMs 已随主动
    //    知识上交移公开区，Hook 已死——本状态机对它们零调用）：新鲜收集器（判齐/判到位的
    //    **逻辑**载体，数据表达不了——种类/型号知识在官邸实现里，判据参数从 meta 取）。
    //    [主] startRun 现场衍生上架；纯函数纪律（同 meta 同输出）。──
    [[nodiscard]] virtual std::unique_ptr<CollectorT> makeCollector(const MetaT &meta) const = 0;

    // [主] 数据链路钩子（finishRun 摘出 meta 后的第二春：成果 + 出处交子类管线处理/保存，
    //   与交协程的恢复器**共享**收集器——管线经 CollectorBase::frameOf 取共寿帧视图）。
    //   指针原样传递不判空（机制层不替消费者做判断——由最终解引用者自判：取消路径成果
    //   为空、空闲兜底两者皆空）。默认无管线丢弃（Serial/Sleep 不覆写）；HfnlDevice
    //   覆写=自判 + 盖帧时刻直投 processor。协程 resume 之后才被调（见 finishRun 定序）。
    virtual void consumeData(const std::shared_ptr<const CollectorT> & /*collector*/,
                             const std::shared_ptr<const MetaT> & /*meta*/) {}

    // [worker] 会话上行回调 = **Device 侧 RX 裁决执行站点**（成员 lambda：定义点在类内，
    //   闭包体直接可及私有成员与私有虚——不再经成员函数转发层，链路一眼见底。与 Handle 侧
    //   run 的 sink 站点同构：器出裁决、宿主执行动作——响应器统一）：私有虚 parseData 解
    //   语义（const& 接住返回值，延寿到语句尾、零具名拷贝）→ load 收集器（局部强引用保活
    //   整包处理期，主线程换/清架都不慌；空=idle 丢包）→ **raw + data 双流喂入**（一次调用
    //   链内 raw 全程存活，两个句柄一并递到消费点，收集器自选）→ 裁决执行：
    //   · down → handle_.send（词汇 payload 过 TX 裁决组包上线——与 Handle 站点的"线上帧
    //     down 原语直发"差一层，各自正确；现役 Collector 全不 down，通道留给应答式采集）；
    //   · exit → 当场下架（后续包立即静默）+ hop 回主线程收尾（交付判齐容器）；
    //   · up → 本站点**无消费者**（语义层即终点——上层出口是协程交付与 consumeData 管线，
    //     都走 exit 收割）：恒空约定不接线，留待有消费者（无消费者不提前开口）。
    //   超时摘架与本包判齐赛跑的极端窗口：判齐的旧容器数据完整有效，照常交付正确；
    //   二次 finishRun 由摘出物皆空 + one-shot 恢复器闭环（见 timeout()）。
    //   **声明必须先于 handle_**（成员按声明序初始化，ctor 把成品转交 Handle）。
    const DataCallback onData_ = [this](const QByteArray &raw)
    {
        const QByteArray &data = parseData(raw); // 每包必经（官邸覆写内挂实时展示）
        auto c = collector_.load();
        if (!c)
            return;
        const RxRuling r = c->feed(raw, data);
        if (!r.down.isEmpty())
            handle_.send(r.down);
        if (r.exit)
        {
            collector_.store(nullptr); // 先下架再 hop：已判齐容器不再受喂
            QMetaObject::invokeMethod(
                this,
                [this, res = std::shared_ptr<const CollectorT>(std::move(c))]() mutable
                { finishRun(std::move(res)); },
                Qt::QueuedConnection);
        }
    };

    HandleT handle_;

    // [跨线程：原子] 收集器即状态机（空=idle / 非空=收集中）：主线程 makeCollector 上架
    // （startRun）、clearRun / timeout 下架（timeout 的 exchange 只 move 指针交付不解引用），
    // 上架后主线程不再解引用；worker 每包 load 局部强引用喂入、判齐自行下架。MSVC
    // atomic<shared_ptr> 是自旋锁实现（非 lock-free），但 store 一个 run 仅数次、竞争趋零
    // ——每包代价一次自旋锁 + refcount ±1，纳秒级。
    std::atomic<std::shared_ptr<CollectorT>> collector_;
    std::weak_ptr<const MetaT> cachedMeta_; // [仅主] 唯一事实源的 weak 观测：Awaiter 持唯一
    // shared——promote 失败即 Awaiter 已亡（worker 读取点随 init 相位消亡，原子性同步降级）。
    DoneFn onDone_; // [仅主] one-shot 恢复器单槽（submitRun 装、clearRun 摘出即清）
    // [仅主] 设备级中止命令落地（awaiter 衍生随 submitRun 入、clearRun 摘出——取消路径消费）：
    // 主动知识唯一落地项——取消时 awaiter 已不在场，只能由本层代持；数据成员非虚调用，
    // ~Device 兜底路径（具体设备已半毁）照发保真。
    QList<QByteArray> stopCommands_;
};

// 具体设备（SerialDevice / PcapDevice / SleepDevice）连同各自的 Session / Handle
// 定义在各自的 <XxxDevice.h> 里——Session 形态不对齐，经 Device 二次封装才对齐。

// ============================================================
// Locker — per-run 锁的所有者 + 一组设备的 RAII 加锁/释放（层级在 Device/DeviceLock 之上）
//
// 协程顶部 `Locker locker(ptz_, daq_, sleep_);`：构造即现场 new 一把 DeviceLock（本 run
// 独有，不复用持久锁），再逐台 tryLock（&& 折叠，任一失败短路）；operator bool 报是否
// 全部加锁成功，协程一行 `if (!locker) co_return` 即可。锁的唯一强引用在本对象，设备
// 以 weak 观测、promise 以 weak 观测——与 Device 之于 Task 对称。
//
// 析构逐台 releaseLock(lock) 后锁随本对象一起亡，所有 weak 过期：未获 / 他占的设备谓词
// 不匹配，不会误伤别的模块，部分加锁失败时也能安全收尾。任何出口（早退 / 失败 / 取消 /
// 协程帧销毁）都自动释放并销毁锁。
//
// 取锁句柄：协程把 locker.lock() 传给 RunAwaiter（→ submitRun 鉴权 + promise 首挂登记
// 取消回调）。锁不外泄给 RUNManager——手动 stop 改走 DeviceCoro::cancel。
// ============================================================
template <typename... Devs>
class Locker
{
public:
    explicit Locker(Devs &...devs)
        : lock_(std::make_shared<DeviceLock>()), devs_(devs...)
    {
        ok_ = std::apply([this](Devs &...d)
                         { return (d.tryLock(lock_) && ...); }, devs_);
    }

    ~Locker()
    {
        std::apply([this](Devs &...d)
                   { (d.releaseLock(lock_), ...); }, devs_);
    }

    // 全部设备加锁成功才为 true；任一失败即 false（已加的那几台由析构释放）。
    explicit operator bool() const noexcept { return ok_; }

    // 传给 RunAwaiter 的锁句柄（submitRun 鉴权 + promise 首挂登记）。
    [[nodiscard]] const DeviceLockPtr &lock() const noexcept { return lock_; }

    Locker(const Locker &) = delete;
    Locker &operator=(const Locker &) = delete;

private:
    DeviceLockPtr lock_; // 本 run 独有，唯一强引用；设备 / promise 皆 weak 观测
    std::tuple<Devs &...> devs_;
    bool ok_ = false;
};
