#pragma once
#include <atomic>
#include <memory>
#include <tuple>
#include <QMetaObject>
#include <QObject>
#include <QTimer>
#include "Device/HandleBase.h"
#include "Device/TaskBase.h"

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
// 走单槽 C 回调（fn_ + who_）而非 Qt 信号：跨线程那跳由上游 connectionChanged 的
// AutoConnection 负责，requestCancel 触发时已在主线程；协程线性，至多一个登记。
// 仍是 identity 令牌：禁拷贝，object identity 即权限。
// ============================================================
class DeviceLock
{
public:
    DeviceLock() = default;
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;

    using CancelFn = void (*)(void *who);

    // [主] 协程 promise 登记取消回调（单槽，每条协程首挂时登记一次，见 DeviceCoro.h）。
    //   锁是 per-run 的（Locker 现场 new、随协程出口而亡），登记时 who_ 必空——故不再
    //   需要 unregisterSuspend：没有"复用旧锁、旧登记拖到下一 run"的问题，锁亡即连同
    //   who_/fn_ 一起消失，requestCancel 不会打进已死 promise。`if(who_) return` 仅作
    //   防御性兜底（正常路径下 who_ 恒为空）。
    void registerSuspend(void *who, CancelFn fn) noexcept
    {
        who_ = who;
        fn_ = fn;
    }

    // [主] 唤醒当前挂起的协程（若有）取消。断联触发（设备经 lock_ 调）。没人登记
    //      （裸路径 / 无挂起协程）时空触发，无害。
    void requestCancel() noexcept
    {
        if (fn_)
            fn_(who_);
    }

private:
    void *who_ = nullptr;
    CancelFn fn_ = nullptr;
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
//   ① 严格（tryLock / submitTask）= lockMatches + 设备已连(deviceIsOpen)
//   ② 宽松（release / cancel）     = lockMatches（不查 isOpen，断联清理也要能跑）
//   · 空闲时任何锁（含 null）都过 lockMatches —— release/cancel 是 no-op，无害。
//   · 设备被 A 占用时 B（或 null）过不了 —— 跨模块 kill 天然失效。
//
// 锁层 / 任务层各走"清状态 + 通知"两段，结构对称（不再内联耦合）：
//   · finishRun = clearTask（清任务态）+ Task.deliver（带 result 唤醒）。
//   · releaseLock = clearLock（清锁态）+ Lock.requestCancel（带取消唤醒）。
//   releaseLock 不再内联 stopCurrent/finishRun——当年那条"finishRun→…→releaseLock→
//   stopCurrent→finishRun"内联递归链不存在了；现在 requestCancel 绕回 promise.cancel
//   由其 exchange 截断成 no-op，环最多转一圈（见 DeviceCoro promise.cancel）。
// ============================================================
template <typename HandleT, typename PlanT> class Device; // 前向声明：friend 白名单用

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

    // （成果改道口 submitFrame 在模板层 Device<H,T>：参数并入任务后签名要 ResultT/PlanT
    //   族类型，本非模板层给不出——仍是机制层，同文件下移一层。）

protected:
    // 唯一 protected 成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

private:
    // 框架中层白名单：锁谓词 / lock_ 仅 Device<H,T> 可触（friend 不随继承传递——具体设备摸不到）。
    template <typename H, typename P> friend class Device;

    // ── 私有虚可变点：由模板层 Device<H,T> 实现 ──
    [[nodiscard]] virtual bool deviceIsOpen() const noexcept = 0; // → handle().isOpen()

    // 锁谓词：自身未加锁（空闲）或锁匹配。release / cancel 直接用。
    [[nodiscard]] bool lockMatches(const DeviceLockPtr &p) const noexcept
    {
        return lock_.expired() || lock_.lock() == p;
    }
    // 严格谓词：锁验证 + 设备已连。tryLock 与中层 submitTask 用。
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

// 归还锁 ── 三段式，与 Device<H,T>::finishRun 对称（clearTask + Task.deliver ↔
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
// Device<HandleT, PlanT> — 设备模板层：状态机 + 下发任务（旧 DeviceBase + DeviceManager 合并）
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
//        nullptr=idle（无独立 idleFn）。result_ 由 worker 独占（initFn worker 侧 makeResult，全程只
//        worker 碰，无跨线程写）。resendTimer_ 主独占；cachedTask_ 主写 + worker initFn 读 1 次——
//        worker 的 promote 落 shared_ptr<const PlanT>（只读视图编译期强制），主线程 promote 非
//        const（deliver 真突变是主的权力）：视图 const 程度 = 线程权限。
//
// ── 数据流（状态机：nullptr=idle / initFn / accumulateFn）────────────────
//   主线程 onResendTimeout → feed_ = &initFn (atomic store) + 重发命令 + 起 timer
//   worker 拿到包 → onData_ 先经私有虚 parseData 解语义（Serial 折应答帧成角度快照；返空=
//   本批无产出，丢弃）→ 走 feed_ 当前函数（nullptr 则丢包，stop 路径 clearTask 亦 store nullptr）：
//     initFn      : cachedTask_ promote 看 plan → 设备虚工厂 makeResult(plan) 烤入 criteria → 切 accumulate → 处理本包
//     accumulateFn: result_->feed(data)；满则 invokeMethod hop 回主线程 finishRun + feed_=nullptr
//   finishRun (主) → 停 timer + 清 cachedTask_ + plan->deliver(result)
//
// ── 上抛通道（两路完全独立）─────────────────────────────
//   · 任务结果 → 走 Task 自持的数据通道（install 续体 + result 载荷）：Awaiter 提交前
//                install，finishRun lock() promote Task 后调 plan->deliver 写结果并恢复协程。
//   · 设备断联 → 走 Handle 的 Qt 信号 connectionChanged：handleConnChanged 智能择一
//                ——有 Task 走 Task 入口（clearTask+deliver(null)）、否则经 weak 锁
//                requestCancel 唤醒挂在本模块别处的协程（详见该函数）。
//
// ── 基类虚钩子 ──：实现 DeviceBase 的私有虚 deviceIsOpen 与公开纯虚 cancel，让非模板的
//   锁骨架够到本层 —— tryLock/submitTask 经 deviceIsOpen 看 handle().isOpen；
//   cancel 私有 override 走 finishRun。releaseLock 纯还锁，不碰任务层。
// ============================================================
template <typename HandleT, typename PlanT>
class Device : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using TaskType = PlanT; // 给 TaskAwaiter 反查任务类型
    using ResultT = typename PlanT::ResultType;
    // 流水线分支以函数指针形式存在，原子换指针即切状态。函数指针指向静态代码、无生命周期账：
    // onData_ 里 load 出的值哪怕调用期被主线程改写，正在跑的这一帧也能无缝跑到 ret——数据
    // 对象做不到（pointee 可能被 free，必须 refcount 续命）。这是选函数指针而非 atomic<shared_ptr>
    // 的根：换得 lock-free + 零额外分配 + 零 refcount。代价是 Result 退回 worker 独占成员、initFn
    // 须在 worker 侧 makeResult（语义上跨线程读 plan，但 makeResult const、实际安全，纪律兜底）。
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
        //    访问已析构的 feed_ / result_，或对半毁对象做虚调用 parseData（UAF）。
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

    // ── 下发任务 ── 严格口径：canEngage（lockMatches + isOpen；lock 为空即裸路径）
    [[nodiscard]] bool submitTask(std::shared_ptr<PlanT> task, const DeviceLockPtr &lock)
    {
        if (!canEngage(lock))
            return false;
        return startRun(std::move(task));
    }

    // 成果改道口（公开虚，直接虚派发——不设 NVI 皮：机制层没有共有收尾可挂，Task/状态机也
    // 不调本口，皮必然是空的，修正案"纯转发皮不留"）。协程在 co_await 拿到成果后调用——
    // "一份上交（deliver 给协程）、一份交回（本口）"：成果连同**任务原件**（参数已并入任务，
    // 协程自持 shared 到此交回）交回设备，设备转自家处理管线（HfnlDevice：takeFrame 杀鸡
    // 取卵 + 从任务摘参数、盖帧时刻、直投 processor）。基类默认丢弃——无管线设备
    //（Serial/Sleep）不 override。[主] 协程恢复处调用。
    virtual void submitFrame(std::unique_ptr<const ResultT> /*result*/, std::shared_ptr<const PlanT> /*task*/) {}

private:
    // ── 基类私有虚的实现（NVI 可变点；锁骨架经此够到模板层。覆写私有虚合法）──
    void cancel() noexcept override { finishRun(nullptr); }
    [[nodiscard]] bool deviceIsOpen() const noexcept override { return handle_.isOpen(); }

    // ════════════════════════════════════════════════════════════
    // 状态机入口                              [主]
    //
    // 同一时刻只有一个 plan 在飞（RUNManager 单调度）。startRun 在 plan 正在飞时
    // 调，旧 plan 的半填 Result 会被静默丢弃。双重 isOpen 检查（submitTask 入口
    // canEngage 已过一道，这里设备层兜底）：避免鉴权通过、设备已断联的窗口。
    // ════════════════════════════════════════════════════════════
    [[nodiscard]] bool startRun(std::shared_ptr<PlanT> plan)
    {
        if (!plan)
        {
            statusBar_.showMessage("Plan 为空，无法启动运行计划");
            return false;
        }
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法启动运行计划");
            return false;
        }
        cachedTask_.store(plan);
        onResendTimeout();
        return true;
    }

    // [主] 本轮 Task 收尾——两段式：① clearTask 清自身状态机并摘出在飞 Task；
    //   ② 经摘出的 Task.deliver 把 result 闪回协程（同步 resume）。
    //
    // 调用路径：worker 闭包满包 → finishRun(result) 自然完成；其余
    //   （handleConnChanged 断联 / cancel 外部取消 / ~Device 兜底）→ finishRun(nullptr)。
    //   releaseLock 不再进这条路——锁层与停机已解耦。
    //
    // 为何拆两段（关键）：deliver 同步 resume，DAQ 测试这类循环协程会在 resume 里
    //   立刻 co_await 下一个 Task → 同设备 startRun 重建 cachedTask_/feed_/timer。
    //   若清状态与 fire 同处一函数，正确性就只能靠"清在前、fire 在最后一句"的纪律
    //   护着（fire 后再碰任何成员都会损坏 resume 期间重建的新状态）。拆出 clearTask：
    //   它一手包办全部成员清理、返回摘出的 Task；finishRun 之后手里只剩局部 shared，
    //   只对它 deliver——"清在前"成结构事实（clearTask 已返回）、"fire 不碰成员"成
    //   结构事实（够不到 this）。纪律 → 机制。
    //
    //   · result == nullptr 推一条设备级 buildStopCommand()（虚，GMB override 成停转词汇 payload，
    //     DAQ 用基类默认空）；空闲设备（clearTask 返回空）→ 纯 no-op，不向硬件乱发停命令。
    //   · 局部 plan 跨 deliver 把 Task 撑过 resume：resume 内 co_return 析构 Awaiter
    //     （连带其 shared<Task>），靠本局部不悬空。
    void finishRun(std::unique_ptr<const ResultT> result)
    {
        if (auto plan = clearTask())
        {
            if (!result)
                handle_.send(buildStopCommand()); // 虚，派发到具体设备的中止命令（默认空）
            plan->deliver(std::move(result));
        }
    }

    // [主] 停状态机并摘出在飞 Task：promote cachedTask_（失败=Awaiter 已亡 / 裸路径
    //   从没 store → 返回空）、停 timer、清 cachedTask_、feedFn 回 idle。返回后设备
    //   已彻底 idle——后续 deliver→resume 里同设备 startRun 写入的全新状态，本调用链不会
    //   再碰（手里只剩返回的局部 shared）。
    //   幂等：连续调用安全（timer.stop / store({}) / store(nullptr) 都幂等，第二次返回空）。
    //   [[nodiscard]]：摘出的 Task 必须被 deliver，否则协程永远挂起——禁止悄悄丢弃。
    [[nodiscard]] std::shared_ptr<PlanT> clearTask()
    {
        auto plan = cachedTask_.load().lock(); // 先 promote，后清——失败即无在飞 Task
        resendTimer_.stop();
        cachedTask_.store(std::weak_ptr<PlanT>{});
        feed_.store(nullptr, std::memory_order_release);
        return plan;
    }

    // [主] Handle::connectionChanged 处理（AutoConnection 已 queued 到主线程，是一次
    //   全新事件回调，不在 co_return / destroy 栈里，可安全 resume）。断开时按
    //   "有 Task 选 Task 入口 / 没 Task 选 Lock 入口 / 都没有不动"智能择一：
    //     · 本设备有在飞 Task → 协程正挂在本设备：clearTask 摘出后 deliver(nullptr)
    //       唤醒它走向取消。不补发 stop——设备已断，send 必失败。
    //     · 本设备无 Task 但持模块锁 → 协程挂在本模块的别的设备：releaseLock 清本设备
    //       锁态 + 经锁 requestCancel 唤醒它，由它去 cancel 那台在跑的设备（断联连坐）。
    //     · 既无 Task 又无锁 → 本设备与任何协程无关，no-op。
    //   两入口对称择一：Task 入口 = clearTask + Task.deliver；Lock 入口 = releaseLock
    //   （= clearLock + Lock.requestCancel）。不再裸调 requestCancel——清状态那半交给
    //   releaseLock，与 Task 侧"清 + 通知"同构。
    //   重连不上抛——已连成功无"上层应立刻响应"语义。
    void handleConnChanged(bool connected)
    {
        if (connected)
            return;
        if (auto plan = clearTask())
            plan->deliver(nullptr);
        else if (auto l = lock_.lock())
            releaseLock(l);
    }

    // [主] 超时未完成 — 让 worker 下一包重新起 Result + 重发命令。只翻函数指针（lock-free，无数据
    //   搬运）；真正的 makeResult 落在 worker 的 initFn，result_ 始终 worker 独占。
    void onResendTimeout()
    {
        auto plan = cachedTask_.load().lock();
        if (!plan)
            return;
        feed_.store(&initFn, std::memory_order_release);
        handle_.send(plan->commands());
        resendTimer_.start(plan->expectedDurationMs());
    }

    // ── 基类 FeedFn 槽（worker 流水线，子类无需也不应触碰）─────
    //   idle 态 = feed_ 为 nullptr（无独立 idleFn）；onData_ 判空跳过。

    // [worker] 起新 Result，切 accumulate，本包顺手处理。唯一读 cachedTask_ 的 worker 函数：
    //          load().lock() promote 一次到栈上局部，使用期内 plan 不被主线程析构
    //          （promote 失败=Awaiter 已亡，回 idle 丢包）。**promote 落到 const 视图**——
    //          视图的 const 程度 = 本线程的权限：worker 对 plan 只有读权（智能指针**原样**递给
    //          设备虚工厂 makeResult，不解引用造裸引用——寿命随指针自明；Serial 族在工厂内转询
    //          任务的 const makeResult），"跨线程读 plan 实际安全"从纪律兜底升级为编译期强制；
    //          deliver（真突变）是主线程的权力，走主线程 clearTask 的非 const promote。
    static void initFn(Device *self, const QByteArray &raw)
    {
        const std::shared_ptr<const PlanT> plan = self->cachedTask_.load().lock();
        if (!plan)
        {
            self->feed_.store(nullptr, std::memory_order_release);
            return;
        }
        self->result_ = self->makeResult(plan); // 烤入 criteria——问设备不问任务（结果类型随型号走）
        self->feed_.store(&accumulateFn, std::memory_order_release);
        accumulateFn(self, raw);
    }

    // [worker] 喂入；满则 hop 回主线程做善后 + 切回 idle(nullptr)。hop 走 functor 形 invokeMethod
    //          （Qt 6 支持 move-only 参数排队），直接搬 unique_ptr。
    static void accumulateFn(Device *self, const QByteArray &raw)
    {
        if (self->result_->feed(raw))
        {
            // functor 形（lambda）才真支持 move-only 参数排队；PMF 形（&Device::finishRun）
            // 走元类型 marshal，会试图拷贝 unique_ptr。
            QMetaObject::invokeMethod(
                self, 
                [self, r = std::move(self->result_)]() mutable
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

    // [worker] 型号虚工厂——结果容器（判齐/判到位的**逻辑**载体，数据表达不了）随设备走：
    //   Pcap 按卡（HfnlDevice 出 HfnlResult / 国耀出重组容器）、Sleep 族根直出、Serial 族根
    //   转询任务（本族结果种类随任务种类走，见 SqafDevice::makeResult）。任务因此退化成
    //   纯命令载体（型号任务子类消亡）。每次看门狗重发都要**新鲜**容器，故是工厂非预建。
    //   实参即 initFn promote 出的 const 视图智能指针（原样下传，不解引用——寿命随指针自明）。
    //   worker 线程调用安全：const + 只读宪法/任务描述，设备寿命盖过 worker（析构先 join）。
    [[nodiscard]] virtual std::unique_ptr<ResultT> makeResult(const std::shared_ptr<const PlanT> &plan) const = 0;

    // [主] 子类可重写——设备级中止命令（任务取消时 finishRun 发的硬件停机帧）。默认无（DAQ 无 abort 协议）。
    //   从 Task 上移到设备层：Task 只携带运行命令（commands，官邸工厂填发的构造期数据），
    //   "如何停这台设备"是设备自身属性。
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

    std::unique_ptr<ResultT> result_;              // [仅 worker] 独占；initFn 建、accumulateFn 喂/交
    std::atomic<FeedFn> feed_{nullptr};            // [跨线程：原子] nullptr=idle；lock-free
    std::atomic<std::weak_ptr<PlanT>> cachedTask_; // [主写 + worker initFn 读]：weak 观测，Awaiter 持
    // 唯一 shared —— 读侧 .load().lock() promote，promote 失败即 Awaiter 已亡。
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
// 取锁句柄：协程把 locker.lock() 传给 TaskAwaiter（→ submitTask 鉴权 + promise 首挂登记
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

    // 传给 TaskAwaiter 的锁句柄（submitTask 鉴权 + promise 首挂登记）。
    [[nodiscard]] const DeviceLockPtr &lock() const noexcept { return lock_; }

    Locker(const Locker &) = delete;
    Locker &operator=(const Locker &) = delete;

private:
    DeviceLockPtr lock_; // 本 run 独有，唯一强引用；设备 / promise 皆 weak 观测
    std::tuple<Devs &...> devs_;
    bool ok_ = false;
};
