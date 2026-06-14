#pragma once
#include <coroutine>
#include <memory>
#include <utility>
#include "Device/DeviceBase.h"  // DeviceLock / DeviceLockPtr + 设备类型

// ============================================================
// RUNManager 协程支持：可取消的 RunTask + 等待器（基类抽公共，派生只留模板）
//
// · RunTask 替代 QCoro::Task<bool>：promise 持"当前等待器"指针，stop 经协程
//   句柄 → 当前等待器 → 设备 cancel，从而恢复并退出协程（协程内 Locker RAII
//   释放锁）。eager 启动，调用即同步跑 acquire。
// · 取消两条触发都汇到等待器 cancel()：手动 stop（RunTask::requestStop 经协程
//   句柄够到）/ 设备断联（等待器自己监听 lock->deviceLost）。
// ============================================================

// ============================================================
// TaskAwaiterBase — 等待器里"不碰模板"的部分全在这（成员 + 逻辑）
// ============================================================
class TaskAwaiterBase
{
public:
    explicit TaskAwaiterBase(DeviceLockPtr lock) : lock_(std::move(lock)) {}
    virtual ~TaskAwaiterBase() { detach(); }

    TaskAwaiterBase(const TaskAwaiterBase &) = delete;
    TaskAwaiterBase &operator=(const TaskAwaiterBase &) = delete;

    bool await_ready() noexcept { return false; }

    // 取消的执行点（派生：dev_.cancel(lock_)）。手动 stop 与断联最终都调它。
    virtual void cancel() = 0;

protected:
    // 挂起登记：记句柄 + 把自己塞进 promise.currentAwaiter_（stop 经此够到）
    //          + 向锁登记断联回调（断联级联，单槽覆盖式）。
    void registerSuspend(std::coroutine_handle<> h, TaskAwaiterBase **slot) noexcept
    {
        h_ = h;
        cancelSlot_ = slot;
        *slot = this;
        lock_->onLost(&s_lost, this);
    }

    // 撤登记 + 清断联回调。幂等（正常恢复 / submit 失败 / 帧销毁都会走到）。
    void detach() noexcept
    {
        if (cancelSlot_)
        {
            if (*cancelSlot_ == this)
                *cancelSlot_ = nullptr;
            cancelSlot_ = nullptr;
        }
        lock_->clearLost();
    }

    void finishAwait() noexcept
    {
        detach();
        h_ = {};
    }

    const DeviceLockPtr lock_;
    std::coroutine_handle<> h_;
    TaskAwaiterBase **cancelSlot_ = nullptr;

private:
    // 锁断联回调的 C 适配（DeviceLock::fireLost 调）→ 转当前等待器 cancel。
    static void s_lost(void *self) noexcept
    {
        static_cast<TaskAwaiterBase *>(self)->cancel();
    }
};

// ============================================================
// RunTask + promise_type
// ============================================================
class RunTask
{
public:
    struct promise_type
    {
        TaskAwaiterBase *currentAwaiter_ = nullptr;  // 当前挂起点等待器（stop 够到）

        RunTask get_return_object()
        {
            return RunTask{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; }  // eager：调用即跑 acquire
        std::suspend_always final_suspend() noexcept { return {}; }   // 留住帧，RunTask 负责 destroy
        void return_value(bool) noexcept {}                           // 协程 bool 返回不被消费
        void unhandled_exception() noexcept {}                        // 协程体不抛；兜底吞掉
    };

    RunTask() = default;
    explicit RunTask(std::coroutine_handle<promise_type> h) : h_(h) {}
    RunTask(RunTask &&o) noexcept : h_(std::exchange(o.h_, {})) {}
    RunTask &operator=(RunTask &&o) noexcept
    {
        if (this != &o)
        {
            destroy();
            h_ = std::exchange(o.h_, {});
        }
        return *this;
    }
    RunTask(const RunTask &) = delete;
    RunTask &operator=(const RunTask &) = delete;
    ~RunTask() { destroy(); }

    // 协程槽空闲：无协程 或 已结束（co_return 后停在 final_suspend）。
    [[nodiscard]] bool isReady() const { return !h_ || h_.done(); }

    // stop 用：经协程句柄够到当前等待器，让它取消（→ 设备 cancel → 协程退出）。
    void requestStop() const
    {
        if (h_ && !h_.done() && h_.promise().currentAwaiter_)
            h_.promise().currentAwaiter_->cancel();
    }

private:
    void destroy()
    {
        if (h_)
            h_.destroy();  // 含挂起态：跑局部析构（等待器 + Locker）→ 释放锁
        h_ = {};
    }
    std::coroutine_handle<promise_type> h_;
};

// ============================================================
// TaskAwaiter<DeviceT> — 只留"碰模板"的部分（dev_ / task_ / result_）
// ============================================================
template <typename DeviceT>
class TaskAwaiter : public TaskAwaiterBase
{
public:
    using TaskT = typename DeviceT::TaskType;
    using ResultT = typename TaskT::ResultType;

    TaskAwaiter(DeviceT &dev, DeviceLockPtr lock, std::shared_ptr<TaskT> task)
        : TaskAwaiterBase(std::move(lock)), dev_(dev), task_(std::move(task))
    {
        task_->registerDestination(this, &s_deliver);
    }

    ~TaskAwaiter() { task_->unregisterDestination(this); }  // base dtor 随后 detach

    // 模板在 promise 上：登记自己为"当前等待器"（stop 经协程句柄够到）。
    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> h) noexcept
    {
        result_ = nullptr;
        registerSuspend(h, &h.promise().currentAwaiter_);
        if (dev_.submitTask(task_, lock_))
            return true;       // submit 成功 → 真挂起
        detach();              // 失败 → 撤登记/信号，不挂起，落到 await_resume 拿空
        return false;
    }

    std::unique_ptr<ResultT> await_resume() noexcept
    {
        finishAwait();
        return std::move(result_);
    }

    void cancel() override { dev_.cancel(lock_); }

private:
    void deliverResult(std::unique_ptr<ResultT> r) noexcept
    {
        if (!h_)
            return;
        result_ = std::move(r);
        h_.resume();  // 同步：跑协程到 await_resume（那里 finishAwait）
    }

    static void s_deliver(void *user, std::unique_ptr<ResultT> r) noexcept
    {
        static_cast<TaskAwaiter *>(user)->deliverResult(std::move(r));
    }

    DeviceT &dev_;
    const std::shared_ptr<TaskT> task_;
    std::unique_ptr<ResultT> result_;
};
