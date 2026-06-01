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
//   · tryLockXXX() → unique_ptr<Lock, LockDeleter>，空表示已被持有
//   · Lock 本身是 awaitable：co_await lock->assignTask(plan) 提交并等结果
//   · Lock 析构 = 自动停 Device + 通知 DM 槽位归零（RAII）
//   · Device 上抛 result → DeviceManager 静态回调 → 当前 Lock 持有者单播
//   · 设备 disconnect → DeviceManager 自动 cancel 当前 Lock，协程苏醒清理
//
// 派生关系：
//   DeviceManager（设备 + 鉴权 + 单播 result）
//     └── RUNManager（协程编排，把 result 喂给 DataProcessor）
//
// 单主线程访问，无并发，不需要 mutex。
// ============================================================

// ============================================================
// DeviceLock<DeviceT, TaskT> — 单一模板，PTZ/DAQ 各 typedef 一个别名
//
// 之所以两条线能合一：PTZLock 和 DAQLock 的差异只是
//   · 对应的 DeviceT（SerialDevice / PcapDevice）
//   · 对应的 TaskT（PTZTask / DAQTask）
// 而 ResultT 由 TaskT::ResultType 给出，状态机/awaiter 逻辑完全一致。
//
// ── 所有权与观察 ──────────────────────────────────────────
// Lock 由调用方（RUNManager 协程体）独占持有 unique_ptr；DeviceManager
// 仅留裸指针非拥有观察。"独占资源用 unique_ptr"是语义正确的写法——
// shared_ptr 会在类型层面允许"多处共有同一把锁"，跟独占语义打架。
//
// Lock 本身不知道 DM 的存在：dtor 只跑 dev_.stopRun()；槽位归零的活由
// DM 的 unique_ptr 自定义 deleter 干（先 delete 触发 ~Lock，再把 DM 的
// 槽位写回 nullptr）。这样 Lock 不需要 friend DM、不需要持 DM 私有成员
// 的地址；归还锁的职责回到了"拥有者 DM"这一侧，是干净的层次划分。
//
// Lock 不可拷贝、不可移动——地址被 DM 的裸指针观察、被 awaiter 借用。
// ============================================================
template <typename DeviceT, typename TaskT>
class DeviceLock
{
public:
    using ResultT = typename TaskT::ResultType;

    ~DeviceLock() { dev_.stopRun(); }
    // dtor 绝不 resume h_：dtor 在 Task<bool> 销毁协程帧时被触发，
    // h_ 指向的 handle 正在被 destroy，再 resume 是 UB。
    // 帧 destroy() 自身会跑完所有局部 dtor 完成清理。

    DeviceLock(const DeviceLock &) = delete;
    DeviceLock(DeviceLock &&) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
    DeviceLock &operator=(DeviceLock &&) = delete;

    // co_await 一次任务并取结果（nullptr 表示 disconnect / cancel / startRun 失败）
    //
    // Awaiter 只在 co_await 单一子表达式内存活，外层调用方持有的 unique_ptr
    // 保证 Lock 在 await 期间不死。lock 字段用裸指针表达"非拥有借用"。
    struct TaskAwaiter
    {
        DeviceLock *lock;
        std::shared_ptr<const TaskT> task;
        bool startOk = false;

        bool await_ready() noexcept
        {
            // 在 ready 阶段尝试 startRun；失败则不挂起，立即返回 nullptr。
            lock->result_.reset();
            lock->canceled_ = false;
            startOk = lock->dev_.startRun(std::move(task));
            if (!startOk)
                lock->canceled_ = true;
            return !startOk;
        }
        void await_suspend(std::coroutine_handle<> h) noexcept { lock->h_ = h; }
        std::unique_ptr<ResultT> await_resume() noexcept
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
    };

    [[nodiscard]] TaskAwaiter assignTask(std::shared_ptr<const TaskT> task)
    {
        return TaskAwaiter{this, std::move(task)};
    }

private:
    friend class DeviceManager;

    explicit DeviceLock(DeviceT &dev) : dev_(dev) {}

    // DM 单播入口（调用方 unique_ptr 在协程帧内存活，调用期间 self 不死）
    void deliverResult(std::unique_ptr<ResultT> r)
    {
        if (!h_)
            return;
        result_ = std::move(r);
        auto h = h_;
        h_ = {};
        h.resume();
    }

    void cancel()
    {
        canceled_ = true;
        if (h_)
        {
            auto h = h_;
            h_ = {};
            h.resume();
        }
    }

    DeviceT &dev_;                                    // 借引用：Device 永远活在 DM 里
    std::optional<std::unique_ptr<ResultT>> result_;
    std::coroutine_handle<> h_;
    bool canceled_ = false;
};

// 两条线的具体类型别名（对外只看到 PTZLock / DAQLock）
using PTZLock = DeviceLock<SerialDevice, PTZTask>;
using DAQLock = DeviceLock<PcapDevice, DAQTask>;

// ============================================================
// DeviceManager 主体
// ============================================================
class DeviceManager : public QObject
{
    Q_OBJECT

    // ── Lock 自定义 deleter ────────────────────────────────
    // 调用方的 unique_ptr 析构时跑这个：先 delete Lock 触发 ~Lock 的
    // dev_.stopRun()，再把 DM 的观察槽位写回 nullptr。Lock 本身不知道
    // DM 的存在，归还动作发生在"拥有者侧"。
    template <typename LockT>
    struct LockDeleter
    {
        LockT **slot = nullptr;
        void operator()(LockT *p) const noexcept
        {
            delete p;
            if (slot)
                *slot = nullptr;
        }
    };

public:
    using PTZLockPtr = std::unique_ptr<PTZLock, LockDeleter<PTZLock>>;
    using DAQLockPtr = std::unique_ptr<DAQLock, LockDeleter<DAQLock>>;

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
    // 空指针 = 已被别人持有。调用方独占 unique_ptr，类型层面禁止"共持"
    // 这种把锁玩坏的写法（shared_ptr 才允许，这里故意不开口子）。
    [[nodiscard]] PTZLockPtr tryLockPTZ()
    {
        if (ptzLock_)
            return PTZLockPtr(nullptr, {});
        auto *raw = new PTZLock(ptz_);
        ptzLock_ = raw;
        return PTZLockPtr(raw, LockDeleter<PTZLock>{&ptzLock_});
    }
    [[nodiscard]] DAQLockPtr tryLockDAQ()
    {
        if (daqLock_)
            return DAQLockPtr(nullptr, {});
        auto *raw = new DAQLock(daq_);
        daqLock_ = raw;
        return DAQLockPtr(raw, LockDeleter<DAQLock>{&daqLock_});
    }

    // ── Device 访问（const ref 即够）────────────────────
    // Device::handle() 返回的 HandleT 上 connectToDevice /
    // disconnectFromDevice / send 全部 const，外部从这里拿 const ref
    // 就能调通"非任务路径"的所有操作：
    //   mgr.ptz().handle().connectToDevice(p)
    //   mgr.daq().handle().send(d)
    // 任务路径仍必须走 Lock → assignTask，无法绕过鉴权。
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
    // 协程的 await_resume 取到 nullptr → 协程走 cleanup 路径 → Lock 析构 →
    // deleter 把 ptzLock_/daqLock_ 槽位归零。connect 暂无动作（要复用锁
    // 由上层自己 tryLock 即可）。
    void onPTZConnChange(bool connected)
    {
        if (connected || !ptzLock_)
            return;
        ptzLock_->cancel();
    }
    void onDAQConnChange(bool connected)
    {
        if (connected || !daqLock_)
            return;
        daqLock_->cancel();
    }

private:
    PcapDevice daq_;
    SerialDevice ptz_;

    // 当前持锁者的非拥有观察指针：deleter 在调用方 unique_ptr 析构时写回
    // nullptr。raw pointer 在这里表达"非拥有观察 + 占用标志"——正是它的
    // 本职用途，不必为它套 shared/weak 的壳。
    PTZLock *ptzLock_ = nullptr;
    DAQLock *daqLock_ = nullptr;
};
