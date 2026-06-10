#pragma once
#include <coroutine>
#include <memory>
#include "Device/DeviceBase.h"  // DeviceLock / DeviceLockPtr + 设备类型

// ============================================================
// TaskAwaiter<DeviceT> — 协程等待器（红警超时空采矿车模型的协程协作器）
//
// 持三件套：
//   · dev_  —— 目标设备引用（DeviceManager<H,T> 子类），调 submitTask 下发
//   · lock_ —— 鉴权身份（统一 DeviceLock）；析构随作用域死亡
//   · task_ —— 自带闪现锚点，cb / user 在 ctor 注册、dtor 注销
//
// 模板参数从"任务类型"改成"设备类型"：锁层下沉到每台设备后，submitTask 是
// 设备自己的成员（不再有按任务类型分型的重载），等待器直接持设备引用即可。
// 任务类型经 DeviceT::TaskType 反查，结果类型再经 TaskT::ResultType 反查。
//
// 公开接口仅 ctor / dtor / await_ready / await_suspend / await_resume——
// 协程机制需要这五个；其余全部私有。
// ============================================================
template <typename DeviceT>
class TaskAwaiter
{
public:
    using TaskT = typename DeviceT::TaskType;
    using ResultT = typename TaskT::ResultType;

    TaskAwaiter(DeviceT &dev, DeviceLockPtr lock, std::shared_ptr<TaskT> task)
        : dev_(dev), lock_(std::move(lock)), task_(std::move(task))
    {
        task_->registerDestination(this, &s_deliver);
    }

    ~TaskAwaiter()
    {
        // 注销锚点：协程退出后若还有迟到 result 闪来，task 内 cb_ 已置 null，
        // deliverTo 自然静默丢弃。
        task_->unregisterDestination(this);
    }

    TaskAwaiter(const TaskAwaiter &) = delete;
    TaskAwaiter(TaskAwaiter &&) = delete;
    TaskAwaiter &operator=(const TaskAwaiter &) = delete;
    TaskAwaiter &operator=(TaskAwaiter &&) = delete;

    bool await_ready() noexcept { return false; }

    bool await_suspend(std::coroutine_handle<> h) noexcept
    {
        h_ = h;
        result_ = nullptr;
        // submit 成功 → 真挂起；失败 → 不挂起，立即落到 await_resume。
        return dev_.submitTask(task_, lock_);
    }

    std::unique_ptr<ResultT> await_resume() noexcept
    {
        // 唯一恢复汇合点：被 resume 叫醒 / suspend 拒挂起都经此，在此清 h_。
        h_ = {};
        return std::move(result_);
    }

private:
    void deliverResult(std::unique_ptr<ResultT> r) noexcept
    {
        if (!h_)
            return;
        result_ = std::move(r);
        h_.resume();  // 同步：跑协程到 await_resume，那里清 h_
    }

    // Task.cb 触发点；签名跟 TaskBase<ResultT>::ResultCb 对齐。
    static void s_deliver(void *user, std::unique_ptr<ResultT> r) noexcept
    {
        static_cast<TaskAwaiter *>(user)->deliverResult(std::move(r));
    }

    DeviceT &dev_;
    const DeviceLockPtr lock_;
    const std::shared_ptr<TaskT> task_;
    std::unique_ptr<ResultT> result_;
    std::coroutine_handle<> h_;
};
