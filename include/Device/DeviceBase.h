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
#include <QTimer>
#include "Device/HandleBase.h"
#include "Device/CollectorBase.h" // CollectorBase / FramePtr（收集器契约；RunState 在本文件）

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
//   · finishRun = clearRun（清运行态）+ RunState.deliver（带收集器唤醒）。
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

    // （成果改道口 submitFrame 已随"删除 Task"裁决去虚收官邸：采集参数由协程自持、恢复后
    //   随帧交给具体型号的 submitFrame(collector, meta)——消费拓扑上投帧方都拿得到具体型号。）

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

// 归还锁 ── 三段式，与 Device<H,C>::finishRun 对称（clearRun + RunState.deliver ↔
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
// RunState<CollectorT, MetaT> — 机制层 operation-state（运行参数 + 协程恢复器）
//
// 原 Task 类三族的职责按归属拆解后（2026-07-07"删除 Task"+ 同日"参数拉模式"修正）：
//   · **meta 是一次运行的唯一事实源**（协程表达的完整意图：Pcap=PcapAcqMeta、Serial=
//     SerialMoveMeta、Sleep=毫秒数）——本对象持它跨执行周期；命令 / 看门狗 / 收集器都是
//     它的**衍生物**，不落地存储（曾经的 RunSpec 快照被用户否：同时持有 meta 与衍生物，
//     状态同步是分析的无底洞），机制层需要时调设备三私有虚现场衍生（buildCommands /
//     expectedDurationMs / makeCollector——"我持有 meta，随时找子类要"）。
//   · 恢复器是 RunAwaiter 就地成形的类型擦除 lambda（捕获等待器与续体，执行体 = 向等待器
//     提交数据、向句柄恢复协程）——**有意走不出机制层**：官邸/子类只见 meta（纯数据），
//     续体与恢复逻辑对它们不存在（用户裁"Task 和协程恢复器分离"）。
//
// ── 所有权 ≠ 访问权（机制，不靠纪律——原 Task 骨架原样保留）────
//   · RunAwaiter 以 shared_ptr 拥有本对象，设备 cachedRun_ 以 weak 观测。Awaiter 一死 →
//     最后一个 shared 释放 → RunState 亡 → 设备 weak 过期：finishRun promote 失败即静默
//     丢弃，机制上不碰已亡协程。这是"存活信号"。
//   · Awaiter 虽拥有本对象，恢复入口 deliver 却是 private + 友元 Device——只有设备
//     finishRun 能触发恢复。Awaiter resume-incapable 靠访问控制兜底，不靠纪律。
//
// ── 线程纪律 ──：onDone_ 仅主线程（finishRun deliver）；meta 由 worker 经 const 视图读
//   （initFn promote 出 shared_ptr<const RunState>，递给设备 const 虚工厂）。deliver 先
//   exchange 摘恢复器再调（对应原"先清 h_ 再 resume"）——resume 内同设备重建新 run 不被
//   本调用链破坏。
// ============================================================
template <typename CollectorT, typename MetaT>
class RunState
{
public:
    using DoneFn = std::function<void(std::unique_ptr<const CollectorT>)>;

    RunState(MetaT meta, DoneFn onDone)
        : meta_(std::move(meta)), onDone_(std::move(onDone)) {}

    [[nodiscard]] const MetaT &meta() const noexcept { return meta_; }

private:
    template <typename, typename, typename>
    friend class Device; // 只有设备 finishRun 能 deliver（触发协程恢复）

    // [主] finishRun 调：摘出恢复器再调（幂等：二次 deliver 是 no-op）。恢复器执行体
    //      "向等待器提交数据 + 向句柄恢复协程"；resume 期间本对象由 finishRun promote
    //      出的 shared 局部撑活，就地析构 Awaiter（连带最后一个 shared）后仍安全返回。
    void deliver(std::unique_ptr<const CollectorT> collector) noexcept
    {
        if (const auto fn = std::exchange(onDone_, nullptr))
            fn(std::move(collector));
    }

    const MetaT meta_; // 一次运行的唯一事实源（构造期锁定；[worker/主] 经 const 口出借给三虚衍生）
    DoneFn onDone_;    // [主] 协程恢复器（RunAwaiter 装入；deliver 摘出即清）
};

// ============================================================
// Device<HandleT, CollectorT, MetaT> — 设备模板层：状态机 + 下发运行（旧 DeviceBase + DeviceManager 合并）
//
// ── 线程纪律（严格遵守）──────────────────────────────
//   · 主线程函数 / 成员：仅主线程使用       — 标记 [主]
//   · worker 线程函数 / 成员：仅 worker 线程 — 标记 [worker]
//
// ── 线程通信非对称 ─────────────────────────────────────
//   worker → 主：invokeMethod（主是 Qt 事件循环，随便投）
//   主 → worker：atomic<FeedFn>（FeedFn=函数指针；worker 是 pcap_loop / 阻塞 read / cv 等待，
//                一律无事件循环，只能靠原子换函数指针偷改流水线分支）
//   推论：feed_ 是 atomic<void(*)(Device*,const QByteArray&)>，lock-free——函数指针指向静态代码、
//        无生命周期账，onData_ load 出的值哪怕调用期被主线程改写也能跑到 ret（数据做不到，
//        必须 refcount 续命；这是函数指针不可替代的性质，换得 lock-free + 零分配 + 零 refcount）。
//        nullptr=idle（无独立 idleFn）。collector_ 由 worker 独占（initFn worker 侧经 spec 工厂出，
//        全程只 worker 碰，无跨线程写）。resendTimer_ 主独占；cachedRun_ 主写 + worker initFn 读
//        1 次——worker 的 promote 落 shared_ptr<const RunState>（只读视图编译期强制），主线程
//        promote 非 const（deliver 真突变是主的权力）：视图 const 程度 = 线程权限。
//
// ── 数据流（状态机：nullptr=idle / initFn / accumulateFn）────────────────
//   主线程 onResendTimeout → feed_ = &initFn (atomic store) + 重发命令 + 起 timer
//   worker 拿到包 → onData_ 先经私有虚 parseData 解语义（Serial 折应答帧成角度快照；返空=
//   本批无产出，丢弃）→ 走 feed_ 当前函数（nullptr 则丢包，stop 路径 clearRun 亦 store nullptr）：
//     initFn      : cachedRun_ promote 看 run → makeCollector(meta) 现场衍生新鲜容器 → 切 accumulate → 处理本包
//     accumulateFn: collector_->feed(data)；满则 invokeMethod hop 回主线程 finishRun + feed_=nullptr
//   finishRun (主) → 停 timer + 清 cachedRun_ + run->deliver(collector)
//
// ── 上抛通道（两路完全独立）─────────────────────────────
//   · 运行成果 → 走 RunState 自持的数据通道（恢复器 lambda）：Awaiter 提交前装入恢复器，
//                finishRun lock() promote RunState 后调 deliver——恢复器向等待器提交数据并
//                恢复协程。
//   · 设备断联 → 走 Handle 的 Qt 信号 connectionChanged：handleConnChanged 智能择一
//                ——有在飞 run 走 run 入口（clearRun+deliver(null)）、否则经 weak 锁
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
    // 流水线分支以函数指针形式存在，原子换指针即切状态。函数指针指向静态代码、无生命周期账：
    // onData_ 里 load 出的值哪怕调用期被主线程改写，正在跑的这一帧也能无缝跑到 ret——数据
    // 对象做不到（pointee 可能被 free，必须 refcount 续命）。这是选函数指针而非 atomic<shared_ptr>
    // 的根：换得 lock-free + 零额外分配 + 零 refcount。代价是收集器退回 worker 独占成员、initFn
    // 须在 worker 侧经 spec 工厂出容器（跨线程读 spec，但工厂 const 视图调用、实际安全）。
    using FeedFn = void (*)(Device *, const QByteArray &);

    static_assert(std::atomic<FeedFn>::is_always_lock_free,
                  "FeedFn 原子操作必须 lock-free（普通函数指针通常 1 word，应自动满足）");

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, onData_)
    {
        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &Device::onResendTimeout);
        // Handle 连接变更 → 本层处理；AutoConnection 跨线程自动 queued
        connect(&handle_, &HandleT::connectionChanged, this, &Device::handleConnChanged);
    }

    ~Device() override
    {
        // ① 先停 handle 的 I/O worker 并 join（幂等：stopRequested_ + breakLoop + wait）。
        //    必须在任何成员析构之前 join：否则仍在跑的 worker 线程可能回调 onData_，
        //    访问已析构的 feed_ / collector_，或对半毁对象做虚调用 parseData（UAF）。
        //    join 之后再无 worker 回调，下面的 finishRun 与成员析构都在单线程语境下安全。
        handle_.disconnectFromDevice();
        // ② 兜底停机：releaseLock 已与停机解耦，故"任务在飞时强销协程"（唯一路径
        // 是 ~RUNManager：协程成员先于设备析构，coro-teardown 只 reset 锁、不再停
        // 设备）遗留的运行态在此收口——finishRun(nullptr) 把 feed_ 切回 idle 静默
        // worker、停 timer、清 plan。空闲设备调它是 no-op（plan 空，见 finishRun）。
        // 体内调时具体设备已先析构，动态类型是 Device<H,T>，finishRun 是本层私有
        // 实体函数（非虚），安全。
        finishRun(nullptr);
    }

    // Handle 访问 —— 外部拿 const ref 即可调全套：handle().connectToDevice(p) /
    // .disconnectFromDevice() / .send(d)（Handle 对应方法都是 const）。
    [[nodiscard]] const HandleT &handle() const { return handle_; }

    // ── 下发运行 ── 严格口径：canEngage（lockMatches + isOpen；lock 为空即裸路径）。
    // 调用方 = RunAwaiter（机制层调用面）：meta + 恢复器已装进 RunState，Awaiter 持唯一
    // shared 到此提交，本层只 weak 观测（存活信号）。
    [[nodiscard]] bool submitRun(std::shared_ptr<RunState<CollectorT, MetaT>> run, const DeviceLockPtr &lock)
    {
        if (!canEngage(lock))
            return false;
        return startRun(std::move(run));
    }

    // （成果改道口 submitFrame 已随"删除 Task"去虚收官邸：协程自持采集参数，恢复后随帧
    //   交给具体型号的 submitFrame(collector, meta)——本层不再设虚化点。）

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
    // ════════════════════════════════════════════════════════════
    [[nodiscard]] bool startRun(std::shared_ptr<RunState<CollectorT, MetaT>> run)
    {
        if (!run)
        {
            statusBar_.showMessage("运行参数为空，无法启动");
            return false;
        }
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法启动运行计划");
            return false;
        }
        cachedRun_.store(run);
        onResendTimeout();
        return true;
    }

    // [主] 本轮 run 收尾——两段式：① clearRun 清自身状态机并摘出在飞 RunState；
    //   ② 经摘出的 RunState.deliver 把收集器闪回协程（恢复器同步 resume）。
    //
    // 调用路径：worker 闭包满包 → finishRun(collector) 自然完成；其余
    //   （handleConnChanged 断联 / cancel 外部取消 / ~Device 兜底）→ finishRun(nullptr)。
    //   releaseLock 不再进这条路——锁层与停机已解耦。
    //
    // 为何拆两段（关键）：deliver 同步 resume，DAQ 测试这类循环协程会在 resume 里
    //   立刻 co_await 下一个 run → 同设备 startRun 重建 cachedRun_/feed_/timer。
    //   若清状态与 fire 同处一函数，正确性就只能靠"清在前、fire 在最后一句"的纪律
    //   护着（fire 后再碰任何成员都会损坏 resume 期间重建的新状态）。拆出 clearRun：
    //   它一手包办全部成员清理、返回摘出的 RunState；finishRun 之后手里只剩局部 shared，
    //   只对它 deliver——"清在前"成结构事实（clearRun 已返回）、"fire 不碰成员"成
    //   结构事实（够不到 this）。纪律 → 机制。
    //
    //   · collector == nullptr 推一条设备级 buildStopCommand()（虚，GMB override 成停转词汇 payload，
    //     DAQ 用基类默认空）；空闲设备（clearRun 返回空）→ 纯 no-op，不向硬件乱发停命令。
    //   · 局部 run 跨 deliver 把 RunState 撑过 resume：resume 内 co_return 析构 Awaiter
    //     （连带其 shared<RunState>），靠本局部不悬空。
    void finishRun(std::unique_ptr<const CollectorT> collector)
    {
        if (auto run = clearRun())
        {
            if (!collector)
                handle_.send(buildStopCommand()); // 虚，派发到具体设备的中止命令（默认空）
            run->deliver(std::move(collector));
        }
    }

    // [主] 停状态机并摘出在飞 RunState：promote cachedRun_（失败=Awaiter 已亡 / 裸路径
    //   从没 store → 返回空）、停 timer、清 cachedRun_、feedFn 回 idle。返回后设备
    //   已彻底 idle——后续 deliver→resume 里同设备 startRun 写入的全新状态，本调用链不会
    //   再碰（手里只剩返回的局部 shared）。
    //   幂等：连续调用安全（timer.stop / store({}) / store(nullptr) 都幂等，第二次返回空）。
    //   [[nodiscard]]：摘出的 RunState 必须被 deliver，否则协程永远挂起——禁止悄悄丢弃。
    [[nodiscard]] std::shared_ptr<RunState<CollectorT, MetaT>> clearRun()
    {
        auto run = cachedRun_.load().lock(); // 先 promote，后清——失败即无在飞 run
        resendTimer_.stop();
        cachedRun_.store(std::weak_ptr<RunState<CollectorT, MetaT>>{});
        feed_.store(nullptr, std::memory_order_release);
        return run;
    }

    // [主] Handle::connectionChanged 处理（AutoConnection 已 queued 到主线程，是一次
    //   全新事件回调，不在 co_return / destroy 栈里，可安全 resume）。断开时按
    //   "有 run 选 run 入口 / 没 run 选 Lock 入口 / 都没有不动"智能择一：
    //     · 本设备有在飞 run → 协程正挂在本设备：clearRun 摘出后 deliver(nullptr)
    //       唤醒它走向取消。不补发 stop——设备已断，send 必失败。
    //     · 本设备无 run 但持模块锁 → 协程挂在本模块的别的设备：releaseLock 清本设备
    //       锁态 + 经锁 requestCancel 唤醒它，由它去 cancel 那台在跑的设备（断联连坐）。
    //     · 既无 run 又无锁 → 本设备与任何协程无关，no-op。
    //   两入口对称择一：run 入口 = clearRun + RunState.deliver；Lock 入口 = releaseLock
    //   （= clearLock + Lock.requestCancel）。不再裸调 requestCancel——清状态那半交给
    //   releaseLock，与 run 侧"清 + 通知"同构。
    //   重连不上抛——已连成功无"上层应立刻响应"语义。
    void handleConnChanged(bool connected)
    {
        if (connected)
            return;
        if (auto run = clearRun())
            run->deliver(nullptr);
        else if (auto l = lock_.lock())
            releaseLock(l);
    }

    // [主] 超时未完成 — 让 worker 下一包重新起收集器 + 重发命令。只翻函数指针（lock-free，无数据
    //   搬运）；真正的容器创建落在 worker 的 initFn，collector_ 始终 worker 独占。
    //   命令与看门狗时长**现场衍生**（拉模式：meta 是唯一事实源，不存快照——纯函数同 meta
    //   同输出，重发即重算，语义等价"原样重发"）。
    void onResendTimeout()
    {
        auto run = cachedRun_.load().lock();
        if (!run)
            return;
        feed_.store(&initFn, std::memory_order_release);
        handle_.send(buildCommands(run->meta()));
        resendTimer_.start(expectedDurationMs(run->meta()));
    }

    // ── 基类 FeedFn 槽（worker 流水线，子类无需也不应触碰）─────
    //   idle 态 = feed_ 为 nullptr（无独立 idleFn）；onData_ 判空跳过。

    // [worker] 起新收集器，切 accumulate，本包顺手处理。唯一读 cachedRun_ 的 worker 函数：
    //          load().lock() promote 一次到栈上局部，使用期内 run 不被主线程析构
    //          （promote 失败=Awaiter 已亡，回 idle 丢包）。**promote 落到 const 视图**——
    //          视图的 const 程度 = 本线程的权限：worker 对 run 只有读权（meta 经 const 口
    //          出借给设备 const 虚工厂 makeCollector 现场衍生），"跨线程读实际安全"是
    //          编译期强制；deliver（真突变）是主线程的权力，走主线程 clearRun 的非 const
    //          promote。
    static void initFn(Device *self, const QByteArray &raw)
    {
        const std::shared_ptr<const RunState<CollectorT, MetaT>> run = self->cachedRun_.load().lock();
        if (!run)
        {
            self->feed_.store(nullptr, std::memory_order_release);
            return;
        }
        self->collector_ = self->makeCollector(run->meta()); // 新鲜容器——从唯一事实源现场衍生
        self->feed_.store(&accumulateFn, std::memory_order_release);
        accumulateFn(self, raw);
    }

    // [worker] 喂入；满则 hop 回主线程做善后 + 切回 idle(nullptr)。hop 走 functor 形 invokeMethod
    //          （Qt 6 支持 move-only 参数排队），直接搬 unique_ptr。
    static void accumulateFn(Device *self, const QByteArray &raw)
    {
        if (self->collector_->feed(raw))
        {
            // functor 形（lambda）才真支持 move-only 参数排队；PMF 形（&Device::finishRun）
            // 走元类型 marshal，会试图拷贝 unique_ptr。
            QMetaObject::invokeMethod(
                self,
                [self, r = std::move(self->collector_)]() mutable
                { self->finishRun(std::move(r)); },
                Qt::QueuedConnection);
            self->feed_.store(nullptr, std::memory_order_release);
        }
    }

    // [worker] 私有虚可变点：设备数据流的**语义解析**（每包必经，独立于任务存活）。会话协议
    //   只管信封（成帧/校验，见 ProtocolBase），字节到设备这层才有语义——官邸 SqafDevice 折
    //   应答帧成角度滑窗快照（顺带刷状态栏实时角度）；Pcap/Sleep 的会话已交付完整 payload，
    //   用默认透传（QByteArray 隐式共享，按值返回只动 refcount）。产出直接进流水线，**空产出
    //   不设旁路**——判据在 Result（checkComplete 看样本自决），热路径不为它加分支。
    //   与 TX 侧对望：传输协议只管信封，词汇/语义归设备（官邸）。
    [[nodiscard]] virtual QByteArray parseData(const QByteArray &raw) { return raw; }

    // ── 三私有虚：一次运行的三样衍生物，从唯一事实源 meta 现场衍生（拉模式——机制层持
    //    meta"随时找子类要"，不存快照，与 meta 无状态同步问题；曾经的 RunSpec 一次性打包
    //    被用户否）。全部 const + 纯函数纪律（同 meta 同输出）：buildCommands/expectedDurationMs
    //    [主] onResendTimeout 每轮重算；makeCollector [worker] initFn 调（跨线程 const 调用
    //    安全同原 makeResult 先例——只读宪法/意图，设备寿命盖过 worker）。──
    // 运行命令（启动发送 + 看门狗超时重算重发——纯函数语义等价"原样重发"）。
    [[nodiscard]] virtual QList<QByteArray> buildCommands(const MetaT &meta) const = 0;
    // 完成看门狗时长（ms）。
    [[nodiscard]] virtual int expectedDurationMs(const MetaT &meta) const = 0;
    // 新鲜收集器（判齐/判到位的**逻辑**载体，数据表达不了——种类/型号知识在官邸实现里，
    // 判据参数从 meta 取）。每次看门狗重发都要新容器，故是工厂非预建。
    [[nodiscard]] virtual std::unique_ptr<CollectorT> makeCollector(const MetaT &meta) const = 0;

    // [主] 子类可重写——设备级中止命令（任务取消时 finishRun 发的硬件停机帧）。默认无（DAQ 无 abort 协议）。
    //   "如何停这台设备"是设备自身属性，不随 run 走（故无 meta 形参）。
    [[nodiscard]] virtual QList<QByteArray> buildStopCommand() const { return {}; }

    // [worker] 会话上行回调（成员 lambda：定义点在类内，闭包体直接可及私有成员与私有虚——
    //   不再经成员函数转发层，链路一眼见底）：私有虚 parseData 解语义（const& 接住返回值，
    //   延寿到语句尾、零具名拷贝）→ 走 feed_ 当前流水线分支（load 出函数指针即值语义，调用
    //   期不惧主线程改写；nullptr=idle 丢包）。不判空产出——判据在 Result，热路径不加分支。
    //   **声明必须先于 handle_**（成员按声明序初始化，ctor 把成品转交 Handle）。
    const DataCallback onData_ = [this](const QByteArray &raw)
    {
        const QByteArray &data = parseData(raw); // 每包必经（官邸覆写内挂实时展示）
        if (const auto fn = feed_.load(std::memory_order_acquire))
            fn(this, data);
    };

    HandleT handle_;

    std::unique_ptr<CollectorT> collector_; // [仅 worker] 独占；initFn 建、accumulateFn 喂/交
    std::atomic<FeedFn> feed_{nullptr};     // [跨线程：原子] nullptr=idle；lock-free
    std::atomic<std::weak_ptr<RunState<CollectorT, MetaT>>> cachedRun_; // [主写 + worker initFn 读]：weak
    // 观测，Awaiter 持唯一 shared —— 读侧 .load().lock() promote，promote 失败即 Awaiter 已亡。
    QTimer resendTimer_; // [仅主]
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
