#pragma once
#include <QObject>
#include <QtGlobal>
#include <coroutine>
#include <memory>
#include <optional>
#include "Device/DeviceBase.h"
#include "Device/TaskBase.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// DeviceManager — PTZ / DAQ 设备所有权 + 鉴权 + 结果单播
//
// 拥有 Devices；外界（UI / 编排层）想用 Device 必须经过 DeviceManager。
//
// 鉴权基于 Lock 对象（PTZLock / DAQLock）：
//   · tryLockXXX() → unique_ptr<Lock>，空表示已被持有
//   · Lock 本身是 awaitable：co_await lock->assignTask(plan) 提交并等结果
//   · Lock 析构 = 自动停 Device + 归还锁（RAII）
//   · Device 上抛 result → DeviceManager 静态回调 → 当前 Lock 持有者单播
//   · 设备 disconnect → DeviceManager 自动 cancel 当前 Lock，协程苏醒清理
//
// 派生关系：
//   DeviceManager（设备 + 鉴权 + 单播 result）
//     └── RUNManager（协程编排，把 result 喂给 DataProcessor）
//
// 单主线程访问，无并发，不需要 mutex。
// ============================================================

class DeviceManager;

// ============================================================
// PTZLock / DAQLock — 锁 + 协程 awaiter（RAII）
//
// 协程持有方式：
//   auto lock = mgr.tryLockPTZ();
//   if (!lock) co_return false;                     // 没拿到锁
//   auto result = co_await lock->assignTask(plan);  // 提交并等
//   if (!result) co_return false;                   // disconnect / cancel
//
// Lock 不可拷贝、不可移动——地址被 DeviceManager 记着做单播路由，
// 必须固定在 unique_ptr 持有的堆上不动。
// ============================================================
class PTZLock
{
public:
    ~PTZLock();

    PTZLock(const PTZLock &) = delete;
    PTZLock(PTZLock &&) = delete;
    PTZLock &operator=(const PTZLock &) = delete;
    PTZLock &operator=(PTZLock &&) = delete;

    // co_await 一次任务并取结果（nullptr 表示 disconnect 或 cancel）
    struct TaskAwaiter
    {
        PTZLock *lock;
        std::shared_ptr<const PTZTask> task;
        bool startOk = false;

        bool await_ready() noexcept;
        void await_suspend(std::coroutine_handle<> h) noexcept { lock->h_ = h; }
        std::unique_ptr<PTZResult> await_resume() noexcept;
    };

    [[nodiscard]] TaskAwaiter assignTask(std::shared_ptr<const PTZTask> task)
    {
        return TaskAwaiter{this, std::move(task)};
    }

private:
    friend class DeviceManager;
    explicit PTZLock(DeviceManager *mgr) : mgr_(mgr) {}

    // 友元访问通过 PTZLock 自己的成员函数走（避免 friend 关系
    // 是否传递到 nested TaskAwaiter 的标准灰色地带）。
    bool startTask(std::shared_ptr<const PTZTask> task);
    void stopDevice();

    // DeviceManager 单播入口
    void deliverResult(std::unique_ptr<PTZResult> r);
    void cancel();

    DeviceManager *mgr_;
    std::optional<std::unique_ptr<PTZResult>> result_;
    std::coroutine_handle<> h_;
    bool canceled_ = false;
};

class DAQLock
{
public:
    ~DAQLock();

    DAQLock(const DAQLock &) = delete;
    DAQLock(DAQLock &&) = delete;
    DAQLock &operator=(const DAQLock &) = delete;
    DAQLock &operator=(DAQLock &&) = delete;

    struct TaskAwaiter
    {
        DAQLock *lock;
        std::shared_ptr<const DAQTask> task;
        bool startOk = false;

        bool await_ready() noexcept;
        void await_suspend(std::coroutine_handle<> h) noexcept { lock->h_ = h; }
        std::unique_ptr<DAQResult> await_resume() noexcept;
    };

    [[nodiscard]] TaskAwaiter assignTask(std::shared_ptr<const DAQTask> task)
    {
        return TaskAwaiter{this, std::move(task)};
    }

private:
    friend class DeviceManager;
    explicit DAQLock(DeviceManager *mgr) : mgr_(mgr) {}

    bool startTask(std::shared_ptr<const DAQTask> task);
    void stopDevice();

    void deliverResult(std::unique_ptr<DAQResult> r);
    void cancel();

    DeviceManager *mgr_;
    std::optional<std::unique_ptr<DAQResult>> result_;
    std::coroutine_handle<> h_;
    bool canceled_ = false;
};

// ============================================================
// DeviceManager 主体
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
        // Device 的"虚信号" connectionChanged 在 DeviceManager 内部消化：
        // 断开时自动 cancel 当前 Lock，让持有者协程苏醒走 cleanup。
        connect(&ptz_, &SerialDevice::connectionChanged,
                this, &DeviceManager::onPTZConnChange);
        connect(&daq_, &PcapDevice::connectionChanged,
                this, &DeviceManager::onDAQConnChange);
    }

    ~DeviceManager() override = default;

    // ── 拿锁（RAII unique_ptr）────────────────────────────
    // 空指针 = 已被别人持有。
    [[nodiscard]] std::unique_ptr<PTZLock> tryLockPTZ()
    {
        if (ptzLock_)
            return nullptr;
        std::unique_ptr<PTZLock> lock(new PTZLock(this));
        ptzLock_ = lock.get();
        return lock;
    }
    [[nodiscard]] std::unique_ptr<DAQLock> tryLockDAQ()
    {
        if (daqLock_)
            return nullptr;
        std::unique_ptr<DAQLock> lock(new DAQLock(this));
        daqLock_ = lock.get();
        return lock;
    }

    // ── 设备 pass-through（UI 用，非任务路径）────────────
    // 连接 / 断开 / 查询 / 非 Plan 类 rawSend 都从这儿走。
    // 任务路径必须经过 Lock → assignTask，没法绕过鉴权。
    void connectPTZ(const PTZParams &p) { ptz_.connectToDevice(p); }
    void disconnectPTZ() { ptz_.disconnectFromDevice(); }
    void connectDAQ(const DAQParams &p) { daq_.connectToDevice(p); }
    void disconnectDAQ() { daq_.disconnectFromDevice(); }
    [[nodiscard]] bool ptzRawSend(const QByteArray &d) const { return ptz_.rawSend(d); }
    [[nodiscard]] bool daqRawSend(const QByteArray &d) const { return daq_.rawSend(d); }

    // const 只读访问（如 DataProcessor 这种需要 device ref 的消费方）
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }

    // ── Device 上抛 result 的静态回调（注入到 Device handle）──
    // 鉴权 + 单播：无 Lock → 丢；有 Lock → deliverResult 唤醒协程。
    static void onPTZResult(void *user, std::unique_ptr<PTZResult> result)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (!self || !self->ptzLock_)
            return;
        self->ptzLock_->deliverResult(std::move(result));
    }
    static void onDAQResult(void *user, std::unique_ptr<DAQResult> result)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (!self || !self->daqLock_)
            return;
        self->daqLock_->deliverResult(std::move(result));
    }

private slots:
    // ── 连接变更：disconnect 时 cancel 当前 Lock ──────────
    // 协程的 await_resume 会取到 nullptr → 协程走 cleanup 路径 → Lock 析构 →
    // ptzLock_/daqLock_ 自动清空。connect 暂无动作（要复用锁的话由上层
    // 自己 tryLock 即可）。
    void onPTZConnChange(bool connected)
    {
        if (!connected && ptzLock_)
            ptzLock_->cancel();
    }
    void onDAQConnChange(bool connected)
    {
        if (!connected && daqLock_)
            daqLock_->cancel();
    }

private:
    friend class PTZLock;
    friend class DAQLock;

    PcapDevice daq_;
    SerialDevice ptz_;

    // 当前持锁者的非拥有观察指针（Lock 析构时清零）
    PTZLock *ptzLock_ = nullptr;
    DAQLock *daqLock_ = nullptr;
};

// ============================================================
// PTZLock / DAQLock 方法体（在 DeviceManager 后定义，依赖其完整类型）
// ============================================================
inline bool PTZLock::startTask(std::shared_ptr<const PTZTask> task)
{
    return mgr_->ptz_.startRun(std::move(task));
}

inline void PTZLock::stopDevice()
{
    mgr_->ptz_.stopRun();
}

inline PTZLock::~PTZLock()
{
    if (mgr_)
    {
        // Lock 不可移动，只活在协程帧的局部变量里——析构有两条触发路径：
        //   ① 协程自然走完 / co_return / co_await 之后局部退栈：此时 h_ 已被
        //      deliverResult 或 cancel 清空。
        //   ② Task<bool> 被外部 reset，导致 handle.destroy() 销毁协程帧：
        //      析构作为帧销毁过程的一部分调用，此时 h_ 仍指向"正在被销毁
        //      的那个 handle"——千万 ★ 不能 ★ 再 resume，那是 UB；
        //      handle.destroy() 自己会跑完帧内所有局部 dtor 完成清理。
        // 所以 dtor 只做与协程无关的事：停 Device + 归还锁。
        stopDevice();
        if (mgr_->ptzLock_ == this)
            mgr_->ptzLock_ = nullptr;
    }
}

inline bool PTZLock::TaskAwaiter::await_ready() noexcept
{
    // 在 ready 阶段尝试 startRun；失败则不挂起，立即返回 nullptr。
    lock->result_.reset();
    lock->canceled_ = false;
    startOk = lock->startTask(std::move(task));
    if (!startOk)
        lock->canceled_ = true;
    return !startOk;
}

inline std::unique_ptr<PTZResult> PTZLock::TaskAwaiter::await_resume() noexcept
{
    if (lock->canceled_)
    {
        lock->canceled_ = false;
        return nullptr;
    }
    auto r = std::move(*lock->result_);
    lock->result_.reset();
    return r;
}

inline void PTZLock::deliverResult(std::unique_ptr<PTZResult> r)
{
    if (!h_)
        return;
    result_ = std::move(r);
    auto h = h_;
    h_ = {};
    h.resume();
}

inline void PTZLock::cancel()
{
    canceled_ = true;
    if (h_)
    {
        auto h = h_;
        h_ = {};
        h.resume();
    }
}

inline bool DAQLock::startTask(std::shared_ptr<const DAQTask> task)
{
    return mgr_->daq_.startRun(std::move(task));
}

inline void DAQLock::stopDevice()
{
    mgr_->daq_.stopRun();
}

inline DAQLock::~DAQLock()
{
    if (mgr_)
    {
        // 同 PTZLock 注释：dtor 不能 resume h_，handle 可能正在被 destroy。
        stopDevice();
        if (mgr_->daqLock_ == this)
            mgr_->daqLock_ = nullptr;
    }
}

inline bool DAQLock::TaskAwaiter::await_ready() noexcept
{
    lock->result_.reset();
    lock->canceled_ = false;
    startOk = lock->startTask(std::move(task));
    if (!startOk)
        lock->canceled_ = true;
    return !startOk;
}

inline std::unique_ptr<DAQResult> DAQLock::TaskAwaiter::await_resume() noexcept
{
    if (lock->canceled_)
    {
        lock->canceled_ = false;
        return nullptr;
    }
    auto r = std::move(*lock->result_);
    lock->result_.reset();
    return r;
}

inline void DAQLock::deliverResult(std::unique_ptr<DAQResult> r)
{
    if (!h_)
        return;
    result_ = std::move(r);
    auto h = h_;
    h_ = {};
    h.resume();
}

inline void DAQLock::cancel()
{
    canceled_ = true;
    if (h_)
    {
        auto h = h_;
        h_ = {};
        h.resume();
    }
}
