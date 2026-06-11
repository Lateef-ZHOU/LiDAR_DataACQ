#pragma once
#include <atomic>
#include <memory>
#include <tuple>
#include <QMetaObject>
#include <QObject>
#include <QTimer>
#include "Handle/HandleBase.h"
#include "Task/TaskBase.h"

// ============================================================
// DeviceBase<HandleT, PlanT> — 设备模板基类
//
// ── 线程纪律（严格遵守）──────────────────────────────
//   · 主线程函数 / 成员：仅主线程使用       — 标记 [主]
//   · worker 线程函数 / 成员：仅 worker 线程 — 标记 [worker]
//
// ── 线程通信非对称 ─────────────────────────────────────
//   worker → 主：invokeMethod（主是 Qt 事件循环，随便投）
//   主 → worker：atomic FeedFn（worker 是 pcap_loop / readyRead 回调，
//                              无事件循环，只能偷改流水线分支）
//
//   推论：
//   · result_ 由 worker 独占（主无法投递任务，强行共享会要锁）
//   · resendTimer_ 主独占（worker hop 回来改）
//   · feedFn_ 主线程写、worker 读，必须 atomic + lock-free
//   · cachedPlan_ 主线程写、worker initFn 读 1 次（取 Plan 烤 Result
//     的 criteria）—— 类型 shared_ptr<PlanT>，atomic_load/store；
//     局部 shared_ptr 延寿，Plan 只读，多线程安全
//
// ── 数据流（状态机）─────────────────────────────────────
//   主线程 startRun → feedFn_ = initFn (atomic store)
//                         │
//                         ▼
//   worker 拿到包 → 走 feedFn_ 当前函数：
//     initFn      : plan->makeResult() 烤入 criteria，切 accumulate，处理本包
//     accumulateFn: result_->feed(data)；满则 invokeMethod hop + 切回 idle
//     idleFn      : 丢包（stop 路径也走这个）
//
//   accumulateFn 满包 (worker) → invokeMethod 投到主线程 finishRun
//   finishRun (主)             → 停 timer + 清 cachedPlan_ + plan->deliverTo(result)
//
// ── 上抛通道（两路完全独立）─────────────────────────────
//   · 任务结果 → 走 Task 自带的 cb / user（红警超时空采矿车模型）
//                Task 提交前由 Awaiter 烤入 cb，finishRun 直接闪回发起方，
//                DeviceBase 不再做路由分发
//   · 设备断联 → 走 Handle 的 Qt 信号 connectionChanged（DM 自己 connect）
//                DeviceBase 这边只在 handleConnChanged 里跑 finishRun(nullptr)
//                让 task.cb 闪给 Awaiter（若有）；DM 那边订阅同一信号清自己
//                的弱锁。多播通过 Qt signal 多接收方天然支持，无需 DM 转发。
//
// ── Result 契约 ────────────────────────────────────────
//   继承 ResultBase（virtual feed / isComplete + protected QByteArray 存储）
// ============================================================

template <typename HandleT, typename PlanT>
class DeviceBase : public QObject
{
public:
    using ParamType = typename HandleT::ParamType;
    using TaskType = PlanT;  // 给 DeviceManager / TaskAwaiter 反查任务类型
    using ResultT = typename PlanT::ResultType;
    using FeedFn = void (*)(DeviceBase *, const QByteArray &);

    static_assert(std::atomic<FeedFn>::is_always_lock_free,
                  "FeedFn 原子操作必须 lock-free（普通函数指针通常 1 word，应自动满足）");

    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar),
          handle_(statusBar, &DeviceBase::onDataStatic, this)
    {
        resendTimer_.setSingleShot(true);
        connect(&resendTimer_, &QTimer::timeout, this, &DeviceBase::onResendTimeout);
        // Handle 连接变更 → Device 处理；AutoConnection 跨线程自动 queued
        connect(&handle_, &HandleT::connectionChanged,
                this, &DeviceBase::handleConnChanged);
    }

    // ════════════════════════════════════════════════════════════
    // 1. Handle 访问 — 取代过去的 connectToDevice / disconnectFromDevice /
    //    rawSend 三个 pass-through。Handle 的对应方法都是 const，外部拿到
    //    const ref 即可调全套：device.handle().connectToDevice(p) /
    //    .disconnectFromDevice() / .send(d)。
    // ════════════════════════════════════════════════════════════

    [[nodiscard]] const HandleT &handle() const { return handle_; }

protected:
    // ════════════════════════════════════════════════════════════
    // 2. Task                       [主，仅子类 DeviceManager 调用]
    //
    // startRun / finishRun 收紧为 protected：对外只暴露 DeviceManager 的
    // tryLock / submitTask / releaseLock / cancel，裸状态机入口不外泄。
    //
    // 同一时刻只有一个 plan 在飞（RUNManager 单调度）。
    // startRun 在 plan 正在飞时调，旧 plan 的半填 Result 会被静默丢弃。
    // ════════════════════════════════════════════════════════════

    // 双重 isOpen 检查（DM::submitTask 入口已经过一道，这里是设备层兜底）：
    // 因为 DeviceBase 和 DM 都各自订阅 handle 的 connectionChanged 来清理
    // 自己的状态，"设置状态时检查 isOpen" 这条对称纪律也得对齐——两层都
    // 在状态写入前问一次"现在能不能动"，避免 DM 那边鉴权通过、设备这边
    // 已经断联的窗口。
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
        cachedPlan_.store(plan);
        onResendTimeout();
        return true;
    }

    // [主] 本轮 Task 收尾——停状态机 + 把 result 闪回发起方。
    //
    // 调用路径：
    //   · worker accumulateFn 满包  → finishRun(result)   自然完成
    //   · handleConnChanged(false) → finishRun(nullptr)  断联（DM 同步订阅 Qt 信号清弱锁）
    //   · DM::releaseLockXXX        → finishRun(nullptr)  受控释放
    //   · DM::cancelXXX             → finishRun(nullptr)  外部取消
    //
    // 路由：result 直接走当前 cachedPlan_ 的 task.cb / user——红警超时空
    // 采矿车模型，task 自带"闪现锚点"。Task 未注册 cb（裸调用 / Awaiter 已死）
    // → deliverTo 内部静默丢弃 result。
    //
    // result == nullptr 时往硬件推一条 PlanT::buildStopCommand()——PTZ 是
    // PelcoD Stop 帧，DAQ 暂为空。"软件状态机停 + 硬件状态停"两边一致。
    // handle_.send 在断联状态下会失败，但是 silent，无副作用。
    //
    // 顺序：先 sample plan，再清 cachedPlan_，再 fire cb。这样"task.cb
    // 触发时状态机已经回到 idle"——cb 内若立刻发起下一次 startRun 也
    // 不会撞上半清不清的状态。
    //
    // 幂等：多次连续调用安全（timer.stop / store({}) / store(idleFn) 都幂等）。
    // 第二次进来 cachedPlan_ 已经是空，deliverTo 路径自然 no-op。
    void finishRun(std::unique_ptr<ResultT> result)
    {
        auto plan = cachedPlan_.load();
        resendTimer_.stop();
        cachedPlan_.store(std::shared_ptr<PlanT>{});
        feedFn_.store(&idleFn, std::memory_order_release);
        // 不区分"普通取消"和"断联引发的取消"——后者 handle_.send 会被 Handle
        // 的 isOpen 检查静默驳回，硬发也无害。少一个 bool 参数，少一处分支。
        // 若将来 Handle 撤掉这层兜底，需要在这儿加 bool disconnect 区分。
        if (!result)
            handle_.send(PlanT::buildStopCommand());
        if (plan)
            plan->deliverTo(std::move(result));
        // plan 未持回调（裸调用 / Awaiter 已注销）→ deliverTo 内部静默丢弃
    }

protected:
    // ── 子类可见的唯一基类成员：状态栏（实时反馈用）─────
    const AppStatusBar &statusBar_;

private:
    HandleT handle_;

    // ── [仅 worker] ─────────────────────────────────────
    std::unique_ptr<ResultT> result_;

    // ── [跨线程：原子] ──────────────────────────────────
    std::atomic<FeedFn> feedFn_{&idleFn};

    // ── 基类 FeedFn 槽（worker 流水线，子类无需也不应触碰）

    // [worker] 当前无任务，丢包
    static void idleFn(DeviceBase *, const QByteArray &) {}

    // [worker] 起新 Result，切 accumulate，本包顺手处理
    //
    // 唯一访问 cachedPlan_ 的 worker 函数：atomic_load 一次到栈上局部，
    // 局部 shared_ptr 自动延寿，即使主同时 reset 也安全。
    static void initFn(DeviceBase *self, const QByteArray &raw)
    {
        auto plan = self->cachedPlan_.load();
        if (!plan)
        {
            self->feedFn_.store(&idleFn, std::memory_order_release);
            return;
        }
        self->result_ = plan->makeResult(); // 把 criteria 烤进 Result
        self->feedFn_.store(&accumulateFn, std::memory_order_release);
        accumulateFn(self, raw);
    }

    // [worker] 喂入；满则 hop 回主线程做善后 + 切回 idle
    //
    // hop 走的是普通成员函数调用（QMetaObject::invokeMethod functor 形），
    // 不是 signal/slot，所以可以直接搬 unique_ptr —— Qt 6 的 functor 形
    // invokeMethod 支持 move-only 参数。最终上抛给 RUNManager 的回调
    // 也是普通函数指针签名（unique_ptr<ResultT>），全程没有 Qt signal 边界。
    //
    // RAII 收益：万一 invokeMethod 排队失败（目标对象已死等），
    // 裸指针会泄漏；unique_ptr 兜底释放。
    static void accumulateFn(DeviceBase *self, const QByteArray &raw)
    {
        if (self->result_->feed(raw))
        {
            // functor 形（lambda）才真支持 move-only 参数排队；PMF 形
            // (&DeviceBase::finishRun) 走元类型 marshal，会试图拷贝 unique_ptr。
            QMetaObject::invokeMethod(
                self,
                [self, r = std::move(self->result_)]() mutable
                { self->finishRun(std::move(r)); },
                Qt::QueuedConnection);
            self->feedFn_.store(&idleFn, std::memory_order_release);
        }
    }

    // [worker] Handle 回调入口；按 feedFn_ 分发
    static void onDataStatic(void *user, const QByteArray &data)
    {
        auto *self = static_cast<DeviceBase *>(user);
        // 始终调虚钩子（如 PTZ 状态栏实时更新），独立于 Plan 状态
        self->onDataReceived(data);
        self->feedFn_.load(std::memory_order_acquire)(self, data);
    }

    // [worker] 子类可重写——NVI 模式，私有虚函数允许 override
    virtual void onDataReceived(const QByteArray &) {}

protected:
    // [主] Handle::connectionChanged 的处理 —— 虚函数，分层 override。
    //      AutoConnection 自动 queued，到这里已在主线程，可安全 finishRun。
    //
    //      DeviceBase 这层只管"立即停"：断开 → finishRun(nullptr) 经当前
    //      task.cb 闪 null 给协程 Awaiter（若有），coro 走 cleanup 路径。
    //
    //      锁层（DeviceManager）override 本函数：先调 Base:: 停机，再查锁、
    //      经锁 emit deviceLost 连坐停模块、释放自锁。一条信号连接 + 虚分派，
    //      处理顺序由 override 显式保证（不再靠两条 connect 的先后）。
    //      重连不上抛——已连成功没什么"上层应立刻响应"的语义。
    virtual void handleConnChanged(bool connected)
    {
        if (connected)
            return;
        finishRun(nullptr);
    }

private:
    // [主] 超时未完成 — 让 worker 下一包重新起 Result + 重发命令
    void onResendTimeout()
    {
        auto plan = cachedPlan_.load();
        if (!plan)
            return;
        feedFn_.store(&initFn, std::memory_order_release);
        handle_.send(plan->buildCommand());
        resendTimer_.start(plan->expectedDurationMs());
    }

    // [主写 + worker initFn 读]：shared_ptr<PlanT>
    // std::atomic<shared_ptr> 同步；Plan 内容主线程独占可写（Awaiter 设
    // cb / user），worker 只调 const 的 makeResult / buildCommand。无竞争。
    std::atomic<std::shared_ptr<PlanT>> cachedPlan_;
    QTimer resendTimer_; // [仅主]
};

// ============================================================
// DeviceLock — 模块级排他令牌（纯回调令牌，非 QObject）+ 断联回程通道
//
// 没有任何按设备区分的状态——单一类型即可。一个运行模块造一把锁，名下
// 多台设备的 DeviceManager 弱引用都指向同一把（单轴 = PTZ + DAQ + sleep 共享）。
//
// 断联回程不走 Qt 信号，走单槽 C 回调（fn_ + user_）：
//   · 跨线程那一跳由上游 connectionChanged 的 AutoConnection 负责——deviceLost
//     回程触发时（DM::handleConnChanged 内）已在主线程，无需信号做编组。
//   · 协程线性：任一时刻至多挂起一个等待器 → 至多注册一个回调，单槽即足。
//   · 自动断连由等待器自己的 detach()（dtor 兜底）负责 clearLost——锁恒比
//     等待器活得久，不存在悬空锁，只剩悬空回调，detach 已消除之。
//
// 用法：等待器挂起时 onLost 登记自己、detach 时 clearLost；对应设备的
//   DeviceManager 在断联时 fireLost → 唤醒当前等待器 cancel。
//
// 仍是 identity 令牌：禁拷贝，object identity 即权限。
// ============================================================
class DeviceLock
{
public:
    DeviceLock() = default;
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;

    using LostFn = void (*)(void *);

    // [主] 等待器挂起登记 / 注销断联回调（单槽，覆盖式）。
    void onLost(LostFn fn, void *user) noexcept
    {
        fn_ = fn;
        user_ = user;
    }
    void clearLost() noexcept
    {
        fn_ = nullptr;
        user_ = nullptr;
    }

    // [主] 对应设备的 DeviceManager 在断联时调：唤醒当前等待器（若有）。
    //      没人登记（裸路径 / 无挂起等待器）时空触发，无害。
    void fireLost() noexcept
    {
        if (fn_)
            fn_(user_);
    }

private:
    LostFn fn_ = nullptr;
    void *user_ = nullptr;
};

using DeviceLockPtr = std::shared_ptr<DeviceLock>;

// ============================================================
// DeviceManager<HandleT, PlanT> — 单设备的锁层（DeviceBase 与具体设备之间）
//
//   DeviceBase（状态机） ← DeviceManager（锁 + 鉴权） ← 具体设备
//
// 旧设计把"PTZ 锁 + DAQ 锁"两套几乎一样的函数堆在一个大 DeviceManager 里
// （tryLockPTZ / tryLockDAQ / releaseLockPTZ / …）。把锁层下沉到每个设备
// 自己身上后，每台设备只有一份 tryLock / releaseLock / cancel / submitTask，
// 重复消失，设备路由也不必再靠重载/类型分型。
//
// 职责：
//   · 持本设备的 weak_ptr<DeviceLock>，做 identity 鉴权
//   · tryLock / releaseLock / cancel / submitTask（都只针对本设备）
//   · override DeviceBase::handleConnChanged：断联时先让 Base 停机，再经锁
//     emit deviceLost（连坐停本模块）+ releaseLock（清自己的弱锁）。本层不
//     另起 connect，复用 DeviceBase 那一条信号连接 + 虚分派。
//
// 鉴权——对外只有两种口径，共用一个锁谓词：
//   lockMatches(p) = 自身未加锁（空闲）OR 锁匹配
//   ① 严格（tryLock / submitTask）= lockMatches + 设备已连(isOpen)
//   ② 宽松（release / cancel）     = lockMatches（不查 isOpen，断联清理也要能跑）
// 两者只差一个 isOpen；不再有 "!lock || ..." 这类零散特判。
//   · 空闲时任何锁（含 null）都过 lockMatches —— 此时 release/cancel 是 no-op，
//     无害；而 tryLock/submitTask 还要过 isOpen，不会误授权。
//   · 设备被 A 占用时，B（或 null）过不了 lockMatches —— 跨模块 kill 天然失效。
//
// 不是 Q_OBJECT（模板类，moc 不处理）：本层不声明自有 signals/slots，断联
// 处理走虚函数 override（C++ 虚分派，非 moc），无需 moc。
// ============================================================
template <typename HandleT, typename PlanT>
class DeviceManager : public DeviceBase<HandleT, PlanT>
{
public:
    using Base = DeviceBase<HandleT, PlanT>;

    // 断联监听不在这层 connect：DeviceBase 已连 handle 的 connectionChanged
    // 到（虚）handleConnChanged，本层 override 它即可（见下方 protected）。
    using Base::Base;

    ~DeviceManager() override
    {
        // 救命符：正常路径 coro 已 release（弱锁 expired），这里 no-op；
        // 若有 shared_ptr 漏到本对象寿命之外，兜底清理。
        if (auto l = lock_.lock())
            releaseLock(l);
    }

    // ── 登记锁（RUNManager 造好递进来）── 严格口径：lockMatches + isOpen
    [[nodiscard]] bool tryLock(const DeviceLockPtr &lock)
    {
        if (!canEngage(lock))
            return false;
        lock_ = lock;
        return true;
    }

    // ── 下发任务 ── 严格口径：lockMatches + isOpen（lock 为空即裸路径）
    [[nodiscard]] bool submitTask(std::shared_ptr<PlanT> task, const DeviceLockPtr &lock)
    {
        if (!canEngage(lock))
            return false;
        return this->startRun(std::move(task));
    }

    // ── 显式归还 ── 宽松口径：lockMatches（不查 isOpen）
    void releaseLock(const DeviceLockPtr &lock) noexcept
    {
        if (!lockMatches(lock))
            return;
        lock_.reset();
        this->finishRun(nullptr);
    }

    // ── 取消正在等待的协程 ── 宽松口径：lockMatches（不查 isOpen）
    void cancel(const DeviceLockPtr &lock) noexcept
    {
        if (!lockMatches(lock))
            return;
        this->finishRun(nullptr);
    }

protected:
    // 锁层断联处理（override DeviceBase 的虚函数）：
    //   ① 先调 Base:: 让本设备状态机立即停（finishRun(nullptr)）；
    //   ② 断开时若持锁，经锁 fireLost —— 唤醒正挂在本模块某个设备上的
    //      等待器（它向锁登记了断联回调），由等待器 cancel → 协程退出 →
    //      协程内 Locker RAII 释放全部锁。本层不再自己 release（release 是
    //      协程 RAII 的活）。fireLost 同线程同步调用（跨线程那跳由上游
    //      connectionChanged 的 AutoConnection 已经做过）。
    void handleConnChanged(bool connected) override
    {
        Base::handleConnChanged(connected);
        if (connected)
            return;
        if (auto l = lock_.lock())
            l->fireLost();
    }

private:
    // 锁谓词：自身未加锁（空闲）或锁匹配。release / cancel 直接用。
    [[nodiscard]] bool lockMatches(const DeviceLockPtr &p) const noexcept
    {
        return lock_.expired() || lock_.lock() == p;
    }
    // 严格谓词：锁验证 + 设备已连。tryLock / submitTask 用。
    [[nodiscard]] bool canEngage(const DeviceLockPtr &p) const noexcept
    {
        return lockMatches(p) && this->handle().isOpen();
    }

    std::weak_ptr<DeviceLock> lock_;
};

// 具体设备（SerialDevice / PcapDevice / SleepDevice）连同各自的 Session /
// Handle 定义在各自的 <XxxDevice.h> 里——Session 形态不对齐，经 Device 二次
// 封装才对齐，故按设备分文件。

// ============================================================
// Locker — 一把锁 + 一组设备的 RAII 释放（层级在 DeviceManager / DeviceLock 之上）
//
// 协程顶部 `Locker locker(lock, ptz_, daq_, sleep_);`：构造只记下锁与设备，
// 析构时逐台 releaseLock(lock)。任何出口（早退 / 失败 / 取消 / 协程帧销毁）
// 都自动释放——不必每个 co_return 手动 release。
//
// acquire(tryLock) 仍由协程手动做（要决定顺序与各自的失败提示）；Locker 只
// 管释放。未拿到的设备 releaseLock 是 no-op，所以 Locker 放在 tryLock 之前也
// 安全（部分 acquire 失败时，未得到的那几台被 no-op 跳过）。
// ============================================================
template <typename... Devs>
class Locker
{
public:
    explicit Locker(DeviceLockPtr lock, Devs &...devs)
        : lock_(std::move(lock)), devs_(devs...) {}

    ~Locker()
    {
        std::apply([this](Devs &...d) { (d.releaseLock(lock_), ...); }, devs_);
    }

    Locker(const Locker &) = delete;
    Locker &operator=(const Locker &) = delete;

private:
    DeviceLockPtr lock_;
    std::tuple<Devs &...> devs_;
};
