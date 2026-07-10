#pragma once
#include <coroutine>
#include <memory>
#include <utility>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock / DeviceLockPtr + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器（promise 担纲执行上下文）
//
// 定位：设备栈原生 API 是回调形状的（submitRun 收规格+恢复器，完成时 finishRun→
// RunState.deliver 触发恢复器）——本文件把它翻译成 `co_await RunAwaiter{dev, lock, spec}`
// 一行，是 Device 给**调用方**的官方语法糖，与契约同住 Device/ 根：契约面向派生方
// （做一台设备），本件面向调用方（驱动一台设备）。对编排零认知——RUNManager 只是第一个
// 消费者，型号模块（设备自测试协程）等任何上层同样可用。
//
// 命名说明：DeviceCoro（原名 RunCoro，2026-07-06 随出栈改名）是"一次驱动设备的协程"的
// 返回类型（协程句柄 + promise 上下文），与"单台设备一次 I/O 运行"的 RunState
// 是两层东西，勿混。
//
// 三方分工（关键在于"谁触发 resume 的对象必须活得比 resume 久"）：
//   · RunAwaiter（co_await 临时量，resume 期间即析构）—— 挂起时把协程给的 meta 与
//     就地成形的**恢复器 lambda**（捕获等待器与续体：向等待器提交数据、向句柄恢复协程）
//     装进 RunState、把"当前设备"交给 promise、submitRun；恢复时从自己的交付槽取结果。
//     以 shared 拥有 RunState = 唯一存活信号。不自我 resume、不管打断。
//   · RunState（规格 + 恢复器自持；设备 cachedRun_ 仅 weak 观测，Awaiter 持唯一 shared）——
//     完成时设备 finishRun lock() promote 后调 deliver 触发恢复器（见 DeviceBase.h）。
//     正常完成的 resume 落在这；恢复期间 RunState 由 finishRun 的 shared 局部撑活。
//   · promise（定制句柄，frame 寿命）—— 只持"当前设备 currentDevice_"（不再持锁），
//     打断时 cancel() → currentDevice_->cancel()（无锁，内部 finishRun）。断联经设备
//     weak 锁 requestCancel、手动 stop 经 DeviceCoro::cancel，都汇到 promise.cancel()。
//     打断的 resume 由设备 finishRun → RunState.deliver 完成，promise 是 durable 的，故全程
//     无"resume 必须最后一句"踩踏。promise 单向注册进锁（cancel 闭包回指），不持锁引用。
//
// DeviceCoro 本身退化为纯协程寿命持有者（eager 启动 + ~DeviceCoro 拆帧 + isReady）。
// ============================================================
class DeviceCoro
{
public:
    struct promise_type
    {
        DeviceBase *currentDevice_ = nullptr; // 当前挂起所在设备（cancel 目标 + 注册载体）

        // 返回类型即 DeviceCoro 本身（协程惯用法）：编译器在此自动找到 promise_type，无需
        // coroutine_traits 特化（那东西只能写在命名空间作用域，搬不进类，是段“魔法”）。
        // body 是 complete-class 上下文，DeviceCoro 在此视为完整，可直接按值返回、inline。
        DeviceCoro get_return_object()
        {
            return DeviceCoro{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; } // eager：调用即跑 acquire
        std::suspend_always final_suspend() noexcept { return {}; }  // 留住帧，DeviceCoro 负责 destroy
        void return_value(bool) noexcept {}                          // 锁是 per-run 的，无需手动撤监听
        void unhandled_exception() noexcept {}                       // 协程体不抛；兜底吞掉

        // 不再需要 detachLock：锁每 run 一把、随 Locker（协程出口）一起死。锁先于/随
        // promise 而亡 → 没有活锁拖着野回调，requestCancel 不会打进已死 promise，无 UAF。
        //
        // promise 不再持锁引用（曾经的 lockW_ 已删）：锁的所有者唯一是 Locker，promise
        //   只把自己（cancel 闭包）单向注册进锁——和 RunState 经恢复器回指等待器同形。
        //   每挂起重登记天然幂等（同一 promise 的同款闭包），省掉"首挂判断"的状态。
        //   闭包捕获裸 this 而非 weak：寿命论证同旧 who_ ——锁 ⊆ 协程帧（Locker 是帧内
        //   局部），锁活着 promise 必活着。（原 C 风格 s_cancel(void*) 适配层已清理——
        //   C 回调只留给 C API 强制处，如 pcap_loop 的 onPacket。）
        void enterAwait(DeviceBase *dev, const DeviceLockPtr &lock) noexcept
        {
            currentDevice_ = dev;
            lock->registerSuspend([this] { cancel(); });
        }

        // 打断入口：断联经锁 requestCancel、手动 stop 经 DeviceCoro::cancel，都汇到这——
        // 停当前设备。dev->cancel 内部 finishRun → Task.deliver → resume，把 null 闪回
        // 挂起的 await。本函数在 durable 的 promise 上，resume 后安全返回。
        //
        // 清在前、发在后（与 finishRun 同构）：先 exchange 摘掉 currentDevice_，再
        // dispatch。取消链本质是个环（Coro→DeviceTask→Awaiter→co_return→DeviceLock
        // →Coro），若信号绕一圈回到本函数（断联广播 / 二次 requestCancel），
        // currentDevice_ 已空 → no-op，环最多转一圈即止，结构上不重入。
        //
        // dev->cancel 不带锁：promise 只 cancel 自己的 currentDevice_——那必然是本协程
        //   await、本协程 Locker 锁住的设备，旧的 lockMatches 校验恒真，是死防御，删之。
        void cancel() noexcept
        {
            if (auto *dev = std::exchange(currentDevice_, nullptr))
                dev->cancel();
        }
    };

    // 句柄持有者：默认空槽（h_ 为 null，isReady 真）；有参构造从 get_return_object 来。
    // 不可拷贝（一个帧只能一个主），可移动——movability 在 DeviceCoro 自己身上：移动构造摘走
    // 源句柄留空壳，移动赋值先整套停掉旧帧再接管新帧。调用方直接按值存槽，start 里
    // 的 `xxxCoro_ = runXxx()` 就是这条移动赋值，连带一套“停旧 + 启新”。
    DeviceCoro() noexcept = default;
    explicit DeviceCoro(std::coroutine_handle<promise_type> h) noexcept : h_(h) {}
    DeviceCoro(const DeviceCoro &) = delete;
    DeviceCoro &operator=(const DeviceCoro &) = delete;
    DeviceCoro(DeviceCoro &&o) noexcept : h_(std::exchange(o.h_, {})) {}
    DeviceCoro &operator=(DeviceCoro &&o) noexcept
    {
        if (this != &o)
        {
            teardown();                  // ① 整套停掉旧帧（cancel → destroy）
            h_ = std::exchange(o.h_, {}); // ② 接管新帧，源置空
        }
        return *this;
    }

    // 析构 = 拆帧（见 teardown）。
    ~DeviceCoro() { teardown(); }

    // 协程槽空闲：无协程 或 已结束（co_return 后停在 final_suspend）。
    [[nodiscard]] bool isReady() const { return !h_ || h_.done(); }

    // [主] 手动 stop 入口：协程槽的持有者（RUNManager / 型号模块）直接 poke promise.cancel
    //   ——锁是协程内 Locker 私有，持有者拿不到也不需要它的句柄。已结束 / 空协程
    //   → no-op（promise.cancel 内 currentDevice_ 已空亦再兜一道）。
    void cancel()
    {
        if (h_ && !h_.done())
            h_.promise().cancel();
    }

private:
    // 拆帧两拍（析构 / 移动赋值共用）：① 未结束先 cancel 让协程优雅退出到 co_return
    //   （finishRun 给设备发 stop、~Locker 在干净栈上放锁）；② 内建 h.destroy() 释放帧。
    // 顺序铁律：cancel 必须在 h.destroy() 之前。直接对挂起协程调内建 destroy，其拆局部
    //   时 ~Locker→releaseLock→requestCancel 会 resume 一个正被销毁的协程 = UB；语言不给
    //   "局部拆解前"的 promise hook，故由这里保证顺序（见文件头）。
    void teardown() noexcept
    {
        cancel(); // ① 优雅退出（done / 空 → no-op）
        if (h_)
            h_.destroy(); // ② 释放帧
    }

    std::coroutine_handle<promise_type> h_{}; // 默认空；移动时被摘走/置空
};

// ============================================================
// RunAwaiter<DeviceT> — 等待器（meta 进、收集器出；operation-state 在机制层 RunState）
//
// 以 shared_ptr 拥有 RunState（state_）——设备 cachedRun_ 以 weak 观测，shared 引用计数
// 就是存活信号：全亡则设备 weak 过期，finishRun promote 失败即不碰已亡协程，无需 disarm。
// 协程只递**运行参数 meta**（一次运行的唯一事实源）：命令 / 看门狗 / 收集器由设备三私有虚
// 从 meta 现场衍生（拉模式——不再有官邸工厂的快照打包）。恢复器是 await_suspend 就地成形
// 的类型擦除 lambda：捕获等待器（this）与续体（h），执行体"向等待器交付槽提交数据、向句柄
// 恢复协程"——lambda 随 RunState 走，**协程恢复机制不出 DeviceBase.h**（官邸/子类只见
// meta 纯数据）。捕获 this 安全：Awaiter 是 co_await 全表达式临时量，寿命覆盖挂起到
// resume 完成。Awaiter 虽拥有 RunState，恢复入口 deliver 却私有 + 友元 Device，机制上够
// 不到 resume。不自我 resume、不管打断——打断落在 promise（当前设备 + cancel）。
// ============================================================
template <typename DeviceT>
class RunAwaiter
{
public:
    using CollectorT = typename DeviceT::CollectorType;
    using MetaT = typename DeviceT::MetaType;

    RunAwaiter(DeviceT &dev, DeviceLockPtr lock, MetaT meta)
        : dev_(dev), lock_(std::move(lock)), meta_(std::move(meta)) {}

    RunAwaiter(const RunAwaiter &) = delete;
    RunAwaiter &operator=(const RunAwaiter &) = delete;

    bool await_ready() noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h) noexcept
    {
        h.promise().enterAwait(&dev_, lock_); // promise 记当前设备 + 首挂监听锁
        state_ = std::make_shared<RunState<CollectorT, MetaT>>(
            std::move(meta_),
            [this, h](std::unique_ptr<const CollectorT> collector)
            {
                result_ = std::move(collector); // 向等待器提交数据
                h.resume();                     // 向句柄恢复协程
            });
        // submit 失败 → 返回 false 不挂起，协程径直进 await_resume 取空（交付槽为空）。
        return dev_.submitRun(state_, lock_);
    }

    [[nodiscard]] std::unique_ptr<const CollectorT> await_resume() noexcept { return std::move(result_); }

private:
    DeviceT &dev_;
    const DeviceLockPtr lock_;
    MetaT meta_;                                         // 运行参数（挂起时移入 RunState）
    std::shared_ptr<RunState<CollectorT, MetaT>> state_; // 拥有 RunState = 唯一存活信号；deliver 私有碰不到
    std::unique_ptr<const CollectorT> result_;           // 交付槽（恢复器写、await_resume 取走）
};
