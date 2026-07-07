#pragma once
#include <coroutine>
#include <memory>
#include <utility>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock / DeviceLockPtr + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器（promise 担纲执行上下文）
//
// 定位：设备栈原生 API 是回调形状的（submitTask 收任务，完成时 finishRun→Task.deliver
// 恢复续体）——本文件把它翻译成 `co_await TaskAwaiter{dev, lock, task}` 一行，是 Device
// 给**调用方**的官方语法糖，与五契约同住 Device/ 根：契约面向派生方（做一台设备），
// 本件面向调用方（驱动一台设备）。对编排零认知——RUNManager 只是第一个消费者，
// 型号模块（设备自测试协程）等任何上层同样可用。
//
// 命名说明：DeviceCoro（原名 RunCoro，2026-07-06 随出栈改名）是"一次驱动设备的协程"的
// 返回类型（协程句柄 + promise 上下文），与 TaskBase.h 里"单台设备一次 I/O 任务"的
// Task 是两层东西，勿混。
//
// 三方分工（关键在于"谁触发 resume 的对象必须活得比 resume 久"）：
//   · TaskAwaiter（co_await 临时量，resume 期间即析构）—— 纯数据载体：三函数。
//     挂起时把"续体"install 进 Task、把"当前设备"交给 promise、submit；恢复时
//     从 Task take 结果。以 shared 拥有 Task = 唯一存活信号。不持句柄、不 resume、不管打断。
//   · Task（载荷 + 续体自持；设备 cachedPlan_ 仅 weak 观测，Awaiter 持唯一 shared）——
//     完成时设备 finishRun lock() promote 后调 Task.deliver 写结果并 resume（见 TaskBase.h）。
//     正常完成的 resume 落在这；恢复期间 Task 由 finishRun 的 shared 局部撑活。
//   · promise（定制句柄，frame 寿命）—— 只持"当前设备 currentDevice_"（不再持锁），
//     打断时 cancel() → currentDevice_->cancel()（无锁，内部 finishRun）。断联经设备
//     weak 锁 requestCancel、手动 stop 经 DeviceCoro::cancel，都汇到 promise.cancel()。
//     打断的 resume 由设备 finishRun → Task.deliver 完成，promise 是 durable 的，故全程
//     无"resume 必须最后一句"踩踏。promise 单向注册进锁（Lock.who_ 回指），不持锁引用。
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

        // 不再需要 detachLock：锁每 run 一把、随 Locker（协程出口）一起死。注册时
        // who_ 必空（新锁）→ 不会被拒；锁先于/随 promise 而亡 → 没有活锁拖着野 who_，
        // requestCancel 不会打进已死 promise，无 UAF。
        //
        // promise 不再持锁引用（曾经的 lockW_ 已删）：锁的所有者唯一是 Locker，promise
        //   只把自己（cancel 回调）单向注册进锁——和 Task 经 h_ 回指续体同形（Lock 经
        //   who_ 回指 promise）。注册经 registerSuspend 的 who_ 守卫天然幂等，每挂起调
        //   一次无害，省掉"首挂判断"的状态。
        void enterAwait(DeviceBase *dev, const DeviceLockPtr &lock) noexcept
        {
            currentDevice_ = dev;
            lock->registerSuspend(this, &s_cancel);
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

    private:
        // 锁取消回调的 C 适配（DeviceLock::requestCancel 调）→ 转 promise.cancel。
        static void s_cancel(void *who) noexcept
        {
            static_cast<promise_type *>(who)->cancel();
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
// TaskAwaiter<DeviceT> — 纯数据载体（三函数，载荷折回 Task）
//
// 以 shared_ptr 拥有 Task（task_）——设备 cachedPlan_ 改以 weak 观测后，shared 引用计数
// 就是 Task 的存活信号：全亡则设备 weak 过期，finishRun promote 失败即不碰已亡协程，
// 无需 disarm。协程体可**另持**一份 shared（如 Pcap 投帧后把任务原件交回 submitFrame）——
// 它是协程帧的局部量，随帧同生死，存活信号仍忠实跟踪协程寿命（强销路径先 cancel 到
// co_return 才 destroy，局部 shared 随 co_return 析构）。Awaiter 虽拥有 Task，却只能 install（装自己的
// 续体）/ take（取结果），恢复入口 deliver 私有 + 友元 Device，机制上够不到 resume。
// 不持句柄、不自我 resume、不管打断——这些落在 Task（续体 + deliver）和 promise
// （当前设备 + cancel）。
// ============================================================
template <typename DeviceT>
class TaskAwaiter
{
public:
    using TaskT = typename DeviceT::TaskType;
    using ResultT = typename TaskT::ResultType;

    TaskAwaiter(DeviceT &dev, DeviceLockPtr lock, std::shared_ptr<TaskT> task)
        : dev_(dev), lock_(std::move(lock)), task_(std::move(task)) {}

    TaskAwaiter(const TaskAwaiter &) = delete;
    TaskAwaiter &operator=(const TaskAwaiter &) = delete;

    bool await_ready() noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h) noexcept
    {
        h.promise().enterAwait(&dev_, lock_); // promise 记当前设备 + 首挂监听锁
        task_->install(h);                    // 续体装进 Task（设句柄≠能恢复，deliver 私有）
        // submit 失败 → 返回 false 不挂起，协程径直进 await_resume 取空（Task 里 result 为空）。
        return dev_.submitTask(task_, lock_);
    }

    std::unique_ptr<const ResultT> await_resume() noexcept { return task_->take(); }

private:
    DeviceT &dev_;
    const DeviceLockPtr lock_;
    const std::shared_ptr<TaskT> task_; // 拥有 Task = 唯一存活信号；只 install/take，碰不到 deliver
};
