#pragma once
#include <QObject>
#include <QtGlobal>
#include <coroutine>
#include <memory>
#include "Device/DeviceBase.h"
#include "Device/TaskBase.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// DeviceManager — PTZ / DAQ 设备所有权 + 鉴权 + 结果单播
//
// 拥有 Devices；外界（UI / 编排层）想用 Device 必须经过 DeviceManager。
//
// 鉴权基于 Lock 对象（PTZLock / DAQLock）：
//   · tryLockXXX() → shared_ptr<Lock>，空表示已被持有
//   · Lock 持 Manager 注入的设备操作回调（submit / stop），自身无 per-task 状态
//   · TaskAwaiter 是 awaitable：co_await assignTask(lock, plan)，自身持有协程
//     句柄和结果槽，向 Lock 注册自己作为结果接收人
//   · Lock 析构 = stop 回调触发 → 自动停 Device + weak_ptr expire
//   · 设备 disconnect → DeviceBase::handleConnChanged 在 resultCb_ 通道里
//     直接上抛 nullptr——跟 “任务正常完成” 复用同一根管子
//
// 派生关系：
//   DeviceManager（设备 + 鉴权 + 单播 result）
//     └── RUNManager（协程编排，把 result 喂给 DataProcessor）
//
// 单主线程访问，无并发，不需要 mutex。
// ============================================================

// ============================================================
// 文件结构（自上而下，零前向声明）：
//   ① DeviceLock<TaskT>      — 只持 Manager 注入的回调 + 一对路由槽
//   ② TaskAwaiter<TaskT>     — 自治：持有 h_ / result_ / deliverResult
//   ③ assignTask 自由函数    — 把 (lock, task) 凑成 TaskAwaiter
//   ④ PTZLock / DAQLock      — typedef
//   ⑤ DeviceManager          — 设备所有权 + 鉴权 + 结果路由
//
// 关键解耦：DeviceLock 不知道 TaskAwaiter 的存在，只知道
// "void (*deliver)(void *user, unique_ptr<ResultT>)" 这一签名——
// 协程句柄、唤醒细节都封在 TaskAwaiter 里，Lock 一个字也不提。
// ============================================================

// ============================================================
// ① DeviceLock<TaskT> — 协程与 Manager 之间的约会点（rendezvous）
//
// 状态全是配置型（Manager 在构造时注入 + Awaiter 在 tryStart 注册）：
//   · user_ / submit_ / stop_       构造时 Manager 注入
//   · deliverUser_ / deliver_       每次 tryStart 由 Awaiter 写入
//
// Lock 自身没有协程句柄、没有结果槽——那些是 Awaiter 自己的事。
// Lock 拿到结果（DM 调 deliverResult）后只是按注册的回调把它转出去。
// ============================================================
template <typename TaskT>
class DeviceLock
{
public:
    using ResultT = typename TaskT::ResultType;

    // Manager 注入的设备操作回调（构造时一次性，之后不变）
    using SubmitFn  = bool (*)(void *user, std::shared_ptr<const TaskT>);
    using StopFn    = void (*)(void *user);
    // Awaiter 注册的结果分派回调（每次 tryStart 重写）
    using DeliverFn = void (*)(void *user, std::unique_ptr<ResultT>);

    ~DeviceLock() { stop_(user_); }

    DeviceLock(const DeviceLock &) = delete;
    DeviceLock(DeviceLock &&) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
    DeviceLock &operator=(DeviceLock &&) = delete;

    // ── 给 TaskAwaiter 用的公开接口 ──
    //
    // tryStart: 注册分派回调 + 投递任务。成功 true / 失败 false（自动清注册）。
    bool tryStart(std::shared_ptr<const TaskT> task,
                  void *deliverUser, DeliverFn deliver) noexcept
    {
        deliverUser_ = deliverUser;
        deliver_     = deliver;
        if (submit_(user_, std::move(task)))
            return true;
        deliverUser_ = nullptr;
        deliver_     = nullptr;
        return false;
    }

    // unregister: Awaiter 析构时调，避免悬挂的分派回调被 DM 误触发
    void unregister(void *who) noexcept
    {
        if (deliverUser_ == who)
        {
            deliverUser_ = nullptr;
            deliver_     = nullptr;
        }
    }

private:
    friend class DeviceManager;

    DeviceLock(void *user, SubmitFn submit, StopFn stop)
        : user_(user), submit_(submit), stop_(stop) {}

    // DM 单播入口：把结果按注册的回调转出去；转完即清，防止重入误触
    void deliverResult(std::unique_ptr<ResultT> r)
    {
        if (!deliver_)
            return;
        auto fn = deliver_;
        auto u  = deliverUser_;
        deliver_     = nullptr;
        deliverUser_ = nullptr;
        fn(u, std::move(r));
    }

    void *const    user_;             // Manager 自己（this）
    const SubmitFn submit_;            // Manager 注入：把 task 喂给 Device
    const StopFn   stop_;              // Manager 注入：停设备状态机

    void     *deliverUser_ = nullptr;  // Awaiter 注册：deliver 的 user
    DeliverFn deliver_     = nullptr;  // Awaiter 注册：分派回调
};

// ============================================================
// ② TaskAwaiter<TaskT> — 自治的协程等待器
//
// 持有协程句柄 + 结果槽 + 自己的 deliverResult。await_suspend 时把自己
// 注册给 Lock（C 风格 (this, &s_deliver) 一对）；DM 通过 Lock 转发回来
// 触发 s_deliver → deliverResult → resume。
//
// 析构时主动从 Lock 注销，防止协程帧被强制销毁后留下悬挂注册。
// 不可拷贝/移动：地址被注册给 Lock，必须稳定。
// （C++17 mandatory copy elision 保证 prvalue 返回不需要移动构造。）
// ============================================================
template <typename TaskT>
struct TaskAwaiter
{
    using ResultT = typename TaskT::ResultType;

    DeviceLock<TaskT> *lock;
    std::shared_ptr<const TaskT> task;
    std::unique_ptr<ResultT> result_;
    std::coroutine_handle<> h_;

    TaskAwaiter(const TaskAwaiter &) = delete;
    TaskAwaiter(TaskAwaiter &&) = delete;
    TaskAwaiter &operator=(const TaskAwaiter &) = delete;
    TaskAwaiter &operator=(TaskAwaiter &&) = delete;

    ~TaskAwaiter()
    {
        if (lock)
            lock->unregister(this);
    }

    bool await_ready() noexcept { return false; }   // 总是挂起，suspend 决定

    bool await_suspend(std::coroutine_handle<> h) noexcept
    {
        // ① 自己先把协程句柄存好（回传通道在 this 之内）
        // ② 把 (this, &s_deliver) 注册给 Lock，再投递任务
        h_ = h;
        result_ = nullptr;
        if (lock->tryStart(std::move(task), this, &s_deliver))
            return true;   // 投递成功，挂起等结果
        // 投递失败：清回传通道，立即恢复，await_resume 返回 nullptr
        h_ = {};
        return false;
    }

    std::unique_ptr<ResultT> await_resume() noexcept
    {
        return std::move(result_);
    }

    // 由 Lock 经 s_deliver 转发进来；自己写槽 + 自己 resume
    void deliverResult(std::unique_ptr<ResultT> r) noexcept
    {
        if (!h_)
            return;
        result_ = std::move(r);
        auto h = h_;
        h_ = {};
        h.resume();
    }

    // C 风格 trampoline：把 void* + payload 重新打回成员调用
    static void s_deliver(void *user, std::unique_ptr<ResultT> r) noexcept
    {
        static_cast<TaskAwaiter *>(user)->deliverResult(std::move(r));
    }
};

// ============================================================
// ③ assignTask — 自由函数，构造一次 awaiter
//
// 自由函数而非 Lock 成员：避免 DeviceLock 提到 TaskAwaiter 的名字，
// 从而彻底不需要前向声明（DeviceLock 写在前面就 “干净” 写完）。
// 用 reference 接 Lock；调用方如果持 shared_ptr 写 *lock 即可。
// ============================================================
template <typename TaskT>
[[nodiscard]] TaskAwaiter<TaskT> assignTask(DeviceLock<TaskT> &lock,
                                            std::shared_ptr<const TaskT> task)
{
    return TaskAwaiter<TaskT>{&lock, std::move(task), nullptr, {}};
}

// ④ 两条线的具体类型别名
using PTZLock = DeviceLock<PTZTask>;
using DAQLock = DeviceLock<DAQTask>;

// ============================================================
// ⑤ DeviceManager 主体
// ============================================================
class DeviceManager : public QObject
{
    Q_OBJECT
public:
    explicit DeviceManager(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent),
          daq_(statusBar, this, &DeviceManager::onDAQResult, this),
          ptz_(statusBar, this, &DeviceManager::onPTZResult, this)
    {
        // 不监听 Device::connectionChanged——断开走 resultCb_ 上抛 nullptr，
        // onXXXResult 一处吃下所有上抛事件。
    }

    ~DeviceManager() override = default;

    // ── 拿锁（RAII shared_ptr）────────────────────────────
    // 空指针 = 已被别人持有。Lock 构造时注入 (submit, stop) 这对设备操作
    // 回调，Lock 自己不知道这俩调下去会动什么——是 PTZ 还是 DAQ 完全由
    // DM 选合适的静态助手决定。
    [[nodiscard]] std::shared_ptr<PTZLock> tryLockPTZ()
    {
        if (!ptzLock_.expired())
            return nullptr;
        auto lock = std::shared_ptr<PTZLock>(
            new PTZLock(this, &ptzSubmit, &ptzStop));
        ptzLock_ = lock;
        return lock;
    }
    [[nodiscard]] std::shared_ptr<DAQLock> tryLockDAQ()
    {
        if (!daqLock_.expired())
            return nullptr;
        auto lock = std::shared_ptr<DAQLock>(
            new DAQLock(this, &daqSubmit, &daqStop));
        daqLock_ = lock;
        return lock;
    }

    // ── Device 访问（const ref 即够）────────────────────
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }

    // ── Device 上抛回调（结果 / 断开 / 失败统一通道）──────
    // result 非空 = 任务正常完成；result 为空 = 断开 / 任务异常。两种情形
    // 都走同一条路径喂给 Lock，Lock 再转发给当前注册的 TaskAwaiter。
    static void onPTZResult(void *user, std::unique_ptr<PTZResult> result)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (!self)
            return;
        if (auto p = self->ptzLock_.lock())
            p->deliverResult(std::move(result));
    }
    static void onDAQResult(void *user, std::unique_ptr<DAQResult> result)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (!self)
            return;
        if (auto p = self->daqLock_.lock())
            p->deliverResult(std::move(result));
    }

    // ── Lock 设备操作助手（注入给 Lock）────────────────────
    static bool ptzSubmit(void *user, std::shared_ptr<const PTZTask> task)
    {
        return static_cast<DeviceManager *>(user)->ptz_.startRun(std::move(task));
    }
    static void ptzStop(void *user)
    {
        static_cast<DeviceManager *>(user)->ptz_.stopRun();
    }
    static bool daqSubmit(void *user, std::shared_ptr<const DAQTask> task)
    {
        return static_cast<DeviceManager *>(user)->daq_.startRun(std::move(task));
    }
    static void daqStop(void *user)
    {
        static_cast<DeviceManager *>(user)->daq_.stopRun();
    }

private:
    // DM 内部访问 Lock 私有 deliverResult，需要 friend——已在 Lock 里声明
    // friend class DeviceManager;
    PcapDevice daq_;
    SerialDevice ptz_;

    std::weak_ptr<PTZLock> ptzLock_;
    std::weak_ptr<DAQLock> daqLock_;
};
