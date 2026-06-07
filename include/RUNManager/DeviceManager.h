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
// ============================================================

// ============================================================
// 安全设计哲学（这版的取舍）
//
// Lock 的接口设计在 "私有化封堵" 和 "公开接口 + 自检" 之间选了后者：
//
//   · 回调函数指针（submit_/stop_/deliver_）和 user 私有
//   · 转发方法（startTask/deliverResult）和 register/unregister 公开
//   · 公开方法自身带门槛：
//       registerToXxx       : 已注册即拒绝（防覆盖 / 防劫持）
//       unregisterToXxx     : 不是注册时的 user 即拒绝（防错误注销）
//       startTask/deliverResult : 回调为空即返回 false / no-op（安全静默）
//
// 这种设计跟 RAII 的传统精神更契合——shared_ptr<Lock> 拿到的人可以
// "调" Lock 的方法，但调起来的实际效果由 Lock 自己控制（永远调注册的
// 那一份回调，且无法被替换）。这比 "私有化堵死所有调用" 更符合 C++
// 习惯，也给 DM 提供 ReleaseLock 显式归还接口提供了对称基础。
//
// 不防范的两个场景：
//   ① "回调劫持"：register 第二次时被拒，所以劫持不了
//   ② "资源饿死（偷偷持锁）"：暂不管。私下持着 shared_ptr 也只能
//      调到已经注册的合法回调，不会有 API 泄露
// ============================================================

// ============================================================
// 回调生命周期规则
//
//   ◆ 上层独占下层寿命（by-value 成员、unique_ptr）
//       例：DeviceBase 持 HandleBase / DeviceManager 持 PcapDevice
//       做法：上层构造时一次性注入回调，禁拷贝/移动
//       原理：下层必早于上层析构，回调 user 指针永不悬挂
//
//   ◆ shared_ptr 漂浮，没有独占者
//       例：DeviceLock —— 通过 shared_ptr 传出，三方共持
//       做法：所有上层把自己当 shared_ptr 的"过客"——
//             中途 register / 析构 unregister
//       原理：register/unregister 配对 + 反向 co-own
// ============================================================

// ============================================================
// 文件结构：
//   ① DeviceLock<TaskT>      — 公开 register/unregister + 转发方法；
//                              数据成员（回调指针、user）全部私有
//   ② TaskAwaiter<TaskT>     — co-own Lock；ctor 注册、dtor 注销
//   ③ assignTask 自由函数    — (shared_ptr<Lock>, task) → TaskAwaiter
//   ④ PTZLock / DAQLock      — typedef
//   ⑤ DeviceManager          — tryLock + releaseLock 成对接口
// ============================================================

// ============================================================
// ① DeviceLock<TaskT> — 公开转发接口 + 私有回调存储
// ============================================================
template <typename TaskT>
class DeviceLock
{
public:
    using ResultT = typename TaskT::ResultType;
    // 三个回调都带 origin（= 触发方 self-pointer）：接收方用它做身份核对，
    // 防 "stale Lock 串到当前 DM/Awaiter"。user 是 "我知道你是谁"，
    // origin 是 "我告诉你我是谁"——对称信息，互为防错。
    //
    // 注意 origin 是 DeviceLock*（不是 void*）：Lock 自己生成 origin，
    // 类型完全自知，没必要擦除；保留类型给接收方一份编译期保障。
    using SubmitFn = bool (*)(void *user, DeviceLock *origin, std::shared_ptr<const TaskT>);
    using StopFn = void (*)(void *user, DeviceLock *origin);
    using DeliverFn = void (*)(void *user, DeviceLock *origin, std::unique_ptr<ResultT>);

    DeviceLock() = default;

    // 仅当 Manager 端回调还在注册中才调 stop（否则 Manager 已 unregister，
    // 不该再触碰它的 user 指针）。
    ~DeviceLock()
    {
        //Lock主动发送指令可能越职，暂时不在这里停设备，除非后续遇到结构性问题需要在析构时强制停设备。
        // if (!stop_)
        // {
        //     return;
        // }
        // stop_(managerUser_, this);
    }

    DeviceLock(const DeviceLock &) = delete;
    DeviceLock(DeviceLock &&) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
    DeviceLock &operator=(DeviceLock &&) = delete;

    // ── Manager 端注册 ────────────────────────────────────
    // 已注册时拒绝覆盖（防劫持）；user 不匹配时拒绝注销（防误操作）。
    void registerToManager(void *user, SubmitFn submit, StopFn stop) noexcept
    {
        if (managerUser_)
            return;
        managerUser_ = user;
        submit_ = submit;
        stop_ = stop;
    }
    void unregisterToManager(void *who) noexcept
    {
        if (managerUser_ != who)
            return;
        managerUser_ = nullptr;
        submit_ = nullptr;
        stop_ = nullptr;
    }

    // ── Awaiter 端注册 ────────────────────────────────────
    void registerToAwaiter(void *deliverUser, DeliverFn deliver) noexcept
    {
        if (deliverUser_)
            return;
        deliverUser_ = deliverUser;
        deliver_ = deliver;
    }
    void unregisterToAwaiter(void *who) noexcept
    {
        if (deliverUser_ != who)
            return;
        deliverUser_ = nullptr;
        deliver_ = nullptr;
    }

    // ── 转发：触发已注册的 submit ──
    // Manager 未注册 / 已注销 → 静默失败返回 false，由调用方处理
    bool startTask(std::shared_ptr<const TaskT> task) noexcept
    {
        if (!submit_)
            return false;
        return submit_(managerUser_, this, std::move(task));
    }

    // ── 转发：触发已注册的 deliver ──
    // 纯只读转发：deliver_ / deliverUser_ 的写权归 register/unregisterToAwaiter。
    // fn 同步链路里：resume → 协程跑到 await_resume → co_await 表达式结束 →
    // 旧 Awaiter 析构 → unregisterToAwaiter 自动把槽清掉。所以这里不再越职清空。
    // "fire-once" 由 Awaiter 的 RAII 保证；未注册则静默丢弃。
    void deliverResult(std::unique_ptr<ResultT> r)
    {
        if (!deliver_)
            return;
        deliver_(deliverUser_, this, std::move(r));
    }

private:
    // 回调函数指针 + user 全部私有；外部只能经公开方法间接读写
    void *managerUser_ = nullptr;
    SubmitFn submit_ = nullptr;
    StopFn stop_ = nullptr;

    void *deliverUser_ = nullptr;
    DeliverFn deliver_ = nullptr;
};

// ============================================================
// ② TaskAwaiter<TaskT> — 自治的协程等待器
//
// 持 shared_ptr<Lock> 反向 co-own Lock —— 保证 ctor 到 dtor 这段寿命
// 里 Lock 必活，register / unregister 配对必跑得通。
// ============================================================
template <typename TaskT>
struct TaskAwaiter
{
    using ResultT = typename TaskT::ResultType;

    std::shared_ptr<DeviceLock<TaskT>> lock;
    std::shared_ptr<const TaskT> task;
    std::unique_ptr<ResultT> result_;
    std::coroutine_handle<> h_;

    TaskAwaiter(std::shared_ptr<DeviceLock<TaskT>> l, std::shared_ptr<const TaskT> t)
        : lock(std::move(l)), task(std::move(t))
    {
        lock->registerToAwaiter(this, &s_deliver);
    }

    ~TaskAwaiter()
    {
        lock->unregisterToAwaiter(this);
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
        // 两条路径都汇入 await_resume，h_ 的清零交给那里统一处理。
        return lock->startTask(std::move(task));
    }

    std::unique_ptr<ResultT> await_resume() noexcept
    {
        // 唯一的"恢复汇合点"——不论是被 resume 叫醒还是 suspend 拒挂起，
        // 都经过这里。在此清 h_ 等价于 "本次 await 结束"。
        h_ = {};
        return std::move(result_);
    }

    void deliverResult(std::unique_ptr<ResultT> r) noexcept
    {
        if (!h_)
            return;
        result_ = std::move(r);
        h_.resume();
        // resume() 是同步阻塞：里面会跑协程到 await_resume，那里把 h_ 清掉。
        // resume() 内部已经把 handle 读走，期间 h_ 被清不影响这次跳转。
    }

    static void s_deliver(void *user, DeviceLock<TaskT> *origin,
                          std::unique_ptr<ResultT> r) noexcept
    {
        auto *self = static_cast<TaskAwaiter *>(user);
        // origin 必须是 self 当前 co-own 的那把 Lock。结构上本就不该有别的
        // Lock 拿到 self 的指针，这里是 belt-and-suspenders。
        if (origin != self->lock.get())
            return;
        self->deliverResult(std::move(r));
    }
};

// ============================================================
// ③ assignTask — 自由函数，构造一次 awaiter
// ============================================================
template <typename TaskT>
[[nodiscard]] TaskAwaiter<TaskT> assignTask(std::shared_ptr<DeviceLock<TaskT>> lock,
                                            std::shared_ptr<const TaskT> task)
{
    return TaskAwaiter<TaskT>(std::move(lock), std::move(task));
}

// ④ 两条线的具体类型别名
using PTZLock = DeviceLock<PTZTask>;
using DAQLock = DeviceLock<DAQTask>;

// ============================================================
// ⑤ DeviceManager 主体 —— tryLock / releaseLock 成对接口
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

    // 析构时对仍存活的 Lock 走 releaseLock 清理：断开 "DM 死后被 Lock
    // 残留回调误触" 的悬挂链路。正常架构下两个 weak 此时已 expired
    // （协程帧死在 base class 析构前），releaseLock 是 no-op；但若有
    // 调用方把 shared_ptr 偷出 RUNManager 寿命之外，这就是救命符。
    ~DeviceManager() override
    {
        if (auto p = ptzLock_.lock())
            releaseLockPTZ(p);
        if (auto p = daqLock_.lock())
            releaseLockDAQ(p);
    }

    // ── 拿锁（RAII shared_ptr）────────────────────────────
    // 拒绝条件：① 已被持有  ② 设备未连接（取代 DeviceBase::startRun 里
    // 那条 isOpen 检查；连接状态由 tryLock 守在最前面统一裁决）。
    [[nodiscard]] std::shared_ptr<PTZLock> tryLockPTZ()
    {
        if (!ptzLock_.expired())
            return nullptr;
        if (!ptz_.handle().isOpen())
            return nullptr;
        auto lock = std::make_shared<PTZLock>();
        lock->registerToManager(this, &ptzSubmit, &ptzStop);
        ptzLock_ = lock;
        return lock;
    }
    [[nodiscard]] std::shared_ptr<DAQLock> tryLockDAQ()
    {
        if (!daqLock_.expired())
            return nullptr;
        if (!daq_.handle().isOpen())
            return nullptr;
        auto lock = std::make_shared<DAQLock>();
        lock->registerToManager(this, &daqSubmit, &daqStop);
        daqLock_ = lock;
        return lock;
    }

    // ── 显式归还锁 ────────────────────────────────────────
    // 调用方主动调。流程跟 ~DeviceLock 自然析构对齐：停设备 → 注销 manager
    // 回调 → 清 weak_ptr 槽位。
    //
    // 不匹配时静默 no-op——防止某段 stale 代码持着过期 Lock 误调，
    // 把 DM 当前 Lock 给"释放"了。
    //
    // 调用后剩余的 shared_ptr 副本（如果有）持的 Lock 没了 manager 回调，
    // startTask 走 nullptr 返回 false；deliver 还在，正在等的 Awaiter
    // 不会被强行打断（要打断的话调用方自己 cancel 协程）。Lock 真死时
    // ~DeviceLock 看到 stop_=nullptr 跳过 stop，但设备已在这里停过了。
    // 顺序很重要：先 reset weak、再 unregister、最后才 finishRun。
    // 原因：finishRun 内部会 resultCb_(nullptr)，触发 onPTZResult 再进来——
    // 此时 ptzLock_ 已 reset，onPTZResult 的 `lock()` 返回 null，循环在最外
    // 层就断掉，不会反向打扰 Lock / Awaiter。
    void releaseLockPTZ(const std::shared_ptr<PTZLock> &lock) noexcept
    {
        if (ptzLock_.lock() != lock)
            return;
        ptzLock_.reset();
        lock->unregisterToManager(this);
        ptz_.finishRun(nullptr, false);
    }
    void releaseLockDAQ(const std::shared_ptr<DAQLock> &lock) noexcept
    {
        if (daqLock_.lock() != lock)
            return;
        daqLock_.reset();
        lock->unregisterToManager(this);
        daq_.finishRun(nullptr, false);
    }

    // ── 外部强制取消正在等待的协程 ─────────────────────────
    // 纯信号——只给当前 Awaiter 投 nullptr，绝不替协程清理。
    //   协程拿到 null 后自己跑收尾分支：发 Stop 帧（若需）→ releaseLockXXX
    //   → co_return。锁的"管杀管埋"完全在协程里完成。
    //
    // 这种设计让锁始终是协程的"局部资源"——绝不需要变成 RUNManager 成员，
    // 也不存在锁的职责在两个函数间接力的混乱时序。
    void cancelPTZ() noexcept
    {
        if (auto p = ptzLock_.lock())
            p->deliverResult(nullptr);
    }
    void cancelDAQ() noexcept
    {
        if (auto p = daqLock_.lock())
            p->deliverResult(nullptr);
    }

    // ── Device 访问（const ref 即够）────────────────────
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }

    // ── Device 上抛回调（结果 / 断开 / 失败 / finishRun 反射统一通道）──
    // 默认只转发——所有权回收的责任在协程里 (releaseLockXXX)，DM 不抢。
    //
    // disconnect == true 是唯一例外：设备断联时，有可能"协程未起 / 已退
    // 但 Lock 还被外部持有"，这种边角下没人来收尾。DM 主动 releaseLockXXX
    // 把自己的弱锁清掉、把状态机停干净；如果协程还在等，就在转发 nullptr
    // 时一并唤醒它走自己的清理路径——双重 release 在内部 `weak.lock() != lock`
    // 处幂等短路，无副作用。
    //
    // releaseLockXXX 已先 reset weak，所以它内部触发的 finishRun(nullptr,false)
    // 反射回来这里时，`lock()` 直接返回 null，循环短路。
    static void onPTZResult(void *user, std::unique_ptr<PTZResult> result, bool disconnect)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (!self)
            return;
        auto p = self->ptzLock_.lock();
        if (!p)
            return;
        p->deliverResult(std::move(result));
        if (disconnect)
            self->releaseLockPTZ(p);
    }
    static void onDAQResult(void *user, std::unique_ptr<DAQResult> result, bool disconnect)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (!self)
            return;
        auto p = self->daqLock_.lock();
        if (!p)
            return;
        p->deliverResult(std::move(result));
        if (disconnect)
            self->releaseLockDAQ(p);
    }

    // ── Lock 设备操作助手（中途注入给 Lock）────────────
    // origin 必须等于 DM 当前所持的那把 Lock；不匹配（stale Lock / release
    // 流程进行中 weak_ptr 已 reset）→ 静默拒绝，不触碰设备状态机。
    static bool ptzSubmit(void *user, PTZLock *origin, std::shared_ptr<const PTZTask> task)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (self->ptzLock_.lock().get() != origin)
            return false;
        return self->ptz_.startRun(std::move(task));
    }
    static void ptzStop(void *user, PTZLock *origin)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (self->ptzLock_.lock().get() != origin)
            return;
        self->ptz_.finishRun(nullptr, false);
    }
    static bool daqSubmit(void *user, DAQLock *origin, std::shared_ptr<const DAQTask> task)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (self->daqLock_.lock().get() != origin)
            return false;
        return self->daq_.startRun(std::move(task));
    }
    static void daqStop(void *user, DAQLock *origin)
    {
        auto *self = static_cast<DeviceManager *>(user);
        if (self->daqLock_.lock().get() != origin)
            return;
        self->daq_.finishRun(nullptr, false);
    }

private:
    PcapDevice daq_;
    SerialDevice ptz_;

    std::weak_ptr<PTZLock> ptzLock_;
    std::weak_ptr<DAQLock> daqLock_;
};
