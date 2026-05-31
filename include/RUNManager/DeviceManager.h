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

// ============================================================
// DeviceLock<DeviceT, TaskT> — 单一模板，PTZ/DAQ 各 typedef 一个别名
//
// 之所以两条线能合一：PTZLock 和 DAQLock 的差异只是
//   · 对应的 DeviceT（SerialDevice / PcapDevice）
//   · 对应的 TaskT（PTZTask / DAQTask）
// 而 ResultT 由 TaskT::ResultType 给出，状态机/awaiter 逻辑完全一致。
//
// slotPtr_ 指向 DeviceManager 里那个 typed 槽位（PTZLock* / DAQLock*）。
// dtor 在那个槽位归零，等于自动归还锁；同时停 Device 状态机。
//
// Lock 不可拷贝、不可移动——地址被 DeviceManager 记着做单播路由，
// 必须固定在 unique_ptr 持有的堆上不动。
// ============================================================
template <typename DeviceT, typename TaskT>
class DeviceLock
{
public:
    using ResultT = typename TaskT::ResultType;

    ~DeviceLock()
    {
        // dtor 绝不 resume h_：dtor 大概率在 Task<bool> 销毁协程帧时被
        // 触发，h_ 指向的 handle 正在被 destroy，再 resume 是 UB。
        // 帧 destroy() 自身会跑完所有局部 dtor 完成清理。
        dev_->stopRun();
        if (*slotPtr_ == this)
            *slotPtr_ = nullptr;
    }

    DeviceLock(const DeviceLock &) = delete;
    DeviceLock(DeviceLock &&) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
    DeviceLock &operator=(DeviceLock &&) = delete;

    // co_await 一次任务并取结果（nullptr 表示 disconnect / cancel / startRun 失败）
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
            startOk = lock->dev_->startRun(std::move(task));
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

    DeviceLock(DeviceT *dev, DeviceLock **slotPtr)
        : dev_(dev), slotPtr_(slotPtr) {}

    // DeviceManager 单播入口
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

    DeviceT *dev_;
    DeviceLock **slotPtr_;
    std::optional<std::unique_ptr<ResultT>> result_;
    std::coroutine_handle<> h_;
    bool canceled_ = false;
};

// 两条线的具体类型别名（不暴露 DeviceLock 这个模板名，对外只看到 PTZLock / DAQLock）
using PTZLock = DeviceLock<SerialDevice, PTZTask>;
using DAQLock = DeviceLock<PcapDevice, DAQTask>;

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
        std::unique_ptr<PTZLock> lock(new PTZLock(&ptz_, &ptzLock_));
        ptzLock_ = lock.get();
        return lock;
    }
    [[nodiscard]] std::unique_ptr<DAQLock> tryLockDAQ()
    {
        if (daqLock_)
            return nullptr;
        std::unique_ptr<DAQLock> lock(new DAQLock(&daq_, &daqLock_));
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
    PcapDevice daq_;
    SerialDevice ptz_;

    // 当前持锁者的非拥有观察指针（Lock dtor 通过 slotPtr_ 写回 nullptr）
    PTZLock *ptzLock_ = nullptr;
    DAQLock *daqLock_ = nullptr;
};
