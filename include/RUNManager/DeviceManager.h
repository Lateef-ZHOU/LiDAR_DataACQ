#pragma once
#include <QObject>
#include <QtGlobal>
#include <coroutine>
#include <memory>
#include "Device/DeviceBase.h"
#include "Device/TaskBase.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// DeviceManager — PTZ / DAQ 设备所有权 + 鉴权 + 任务下发
// ============================================================

// ============================================================
// 设计模型：红警超时空采矿车（Task-bound delivery）
//
// Task 不再只是"做什么"——它还自带"做完了回到哪"的闪现锚点（cb + user）。
// 提交前由发起方（TaskAwaiter / 裸调方）调 task->registerDestination 烤入
// 路由信息；result 完成时 DeviceBase::finishRun 直接调 task->deliverTo 闪
// 回发起方，不经任何中间节点。
//
// 角色分工：
//   · Task         — 任务描述 + 自带路由（闪现锚点，TaskBase<ResultT> 托管）
//   · DeviceLock   — 纯设备排他令牌（空实体，object identity 即权限）
//   · TaskAwaiter  — 协程协作器：构造时注册锚点、析构时注销
//   · DeviceBase   — 状态机持有者；finishRun 直接调 task.cb 投递
//   · DeviceManager— 锁分发 + 任务下发（submitTask 成员）+ 断联监听
//
// 鉴权双轨：
//   · 外部（submit）= 身份匹配 OR (DM 空闲 + 设备已连)
//       裸路径接入：传 Lock* = nullptr，要求 DM 空闲且设备已连——跟 tryLock
//       入口的 isOpen 检查对齐。
//   · 内部（release / cancel）= 严格身份核对
//       不查 isOpen，避免"断联→需 release→需 isOpen→失败→锁不放"的死锁。
//
// 两条上抛通道：
//   · 任务结果 → 走 Task 自带 cb（点对点直达发起方）
//   · 设备断联 → 走 Qt signal handle().connectionChanged（DM 自己 connect）
//
// 断联策略：懒发现。设备 X 断联时 DM 只清自己 X-weak 锁，不主动 cancel
// 同 coro 的其它锁。协程下次 touch X 时（submitTask / release）自然发现。
// ============================================================

// ============================================================
// Lock 生命周期规则
//
//   ◆ 上层独占下层寿命（by-value 成员、unique_ptr）
//       例：DeviceBase 持 HandleBase / DeviceManager 持 PcapDevice
//       做法：上层构造时一次性注入回调，禁拷贝/移动
//       原理：下层必早于上层析构，回调 user 指针永不悬挂
//
//   ◆ shared_ptr 漂浮，没有独占者
//       例：DeviceLock —— 通过 shared_ptr 传出，coro + DM 共持
//       做法：DM 仅持 weak_ptr，identity check 由 isCurrentLock 做
//       原理：weak 不延寿，Lock 寿命跟着 coro 的局部 shared_ptr 走
// ============================================================

// ============================================================
// 文件结构：
//   ① DeviceManager 前置声明  — 让 TaskAwaiter 能持 DM* 字段
//   ② DeviceLock<TaskT>       — 空实体令牌，object identity 即权限
//   ③ PTZLock / DAQLock       — typedef
//   ④ TaskAwaiter<TaskT>      — class，权限收紧；ctor 注册锚点；
//                                await_suspend 经 dm->submitTask 下发
//   ⑤ assignTask 自由函数      — (DM*, Lock, Task) → TaskAwaiter
//   ⑥ DeviceManager           — tryLock / releaseLock / cancel / submitTask
// ============================================================

class DeviceManager;

// ============================================================
// ② DeviceLock<TaskT> — 纯设备排他令牌（空实体）
//
// Lock 没有任何内部状态——它的"权限"完全由 object identity 表达：
//   · DM 的 weak_ptr<Lock> 指向哪一把，哪一把就是"当前授权方"
//   · 所有 submit / release / cancel 走 DM 成员函数，传 Lock* 让 DM 比对
// 不再持有 manager-side 回调（也就没有 register/unregister 一整套）。
// ============================================================
template <typename TaskT>
class DeviceLock
{
public:
    DeviceLock() = default;
    ~DeviceLock() = default;

    DeviceLock(const DeviceLock &) = delete;
    DeviceLock(DeviceLock &&) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
    DeviceLock &operator=(DeviceLock &&) = delete;
};

// ③ 两条线的具体类型别名
using PTZLock = DeviceLock<PTZTask>;
using DAQLock = DeviceLock<DAQTask>;

// ============================================================
// ④ TaskAwaiter<TaskT> — 协程等待器（class，私有数据，仅 ctor 入口外可见）
//
// 持三件套：
//   · dm_   —— 非拥有引用，用来调 submitTask 下发任务（运行时晚绑定）
//   · lock_ —— 鉴权身份；析构时随作用域死亡，DM 的 weak 自动 expire
//   · task_ —— 自带闪现锚点，cb / user 在 ctor 注册、dtor 注销
//
// 公开接口仅 ctor、~dtor、await_ready / await_suspend / await_resume——
// 协程机制需要这五个；其它（dm_/lock_/task_ 字段、deliverResult、s_deliver）
// 全部私有，外部不可触碰。
// ============================================================
template <typename TaskT>
class TaskAwaiter
{
public:
    using ResultT = typename TaskT::ResultType;

    TaskAwaiter(DeviceManager &dm,
                std::shared_ptr<DeviceLock<TaskT>> lock,
                std::shared_ptr<TaskT> task)
        : dm_(dm), lock_(std::move(lock)), task_(std::move(task))
    {
        task_->registerDestination(this, &s_deliver);
    }

    ~TaskAwaiter()
    {
        // 注销锚点：万一在协程退出后还有迟到的 result 闪过来，
        // task 内部 cb_ 已置 null，deliverTo 自然静默丢弃。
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
        // 两条路径都汇入 await_resume，h_ 的清零交给那里统一处理。
        return dm_.submitTask(task_, lock_.get());
    }

    std::unique_ptr<ResultT> await_resume() noexcept
    {
        // 唯一的"恢复汇合点"——不论是被 resume 叫醒还是 suspend 拒挂起，
        // 都经过这里。在此清 h_ 等价于 "本次 await 结束"。
        h_ = {};
        return std::move(result_);
    }

private:
    void deliverResult(std::unique_ptr<ResultT> r) noexcept
    {
        if (!h_)
            return;
        result_ = std::move(r);
        h_.resume();
        // resume() 是同步阻塞：里面会跑协程到 await_resume，那里把 h_ 清掉。
        // resume() 内部已经把 handle 读走，期间 h_ 被清不影响这次跳转。
    }

    // Task.cb 触发点。signature 跟 TaskBase<ResultT>::ResultCb 对齐。
    // static 成员函数对私有 deliverResult 有访问权。
    static void s_deliver(void *user, std::unique_ptr<ResultT> r) noexcept
    {
        static_cast<TaskAwaiter *>(user)->deliverResult(std::move(r));
    }

    // ── 数据成员全部私有 ─────────────────────────────────
    // dm_ 是引用——DM 是 RUNManager 基类、Awaiter 由 RUNManager 协程帧
    // 持有，DM 寿命必然覆盖 Awaiter，悬空不可能发生。引用比指针表达更
    // 直接，省一层 nullptr 心智。
    DeviceManager &dm_;
    const std::shared_ptr<DeviceLock<TaskT>> lock_;
    const std::shared_ptr<TaskT> task_;
    std::unique_ptr<ResultT> result_;
    std::coroutine_handle<> h_;
};

// ============================================================
// ⑤ assignTask — 自由函数，把 (DM, Lock, Task) 拼成一次 Awaiter
//
// 上下级约束：DM 在 Awaiter 下层，DM 不该认识 Awaiter——所以把构造责任
// 放在 DM 之外的自由函数里。调用方传 dm 指针进来，由这里"上层组装"。
// ============================================================
template <typename TaskT>
[[nodiscard]] TaskAwaiter<TaskT> assignTask(DeviceManager &dm,
                                            std::shared_ptr<DeviceLock<TaskT>> lock,
                                            std::shared_ptr<TaskT> task)
{
    return TaskAwaiter<TaskT>(dm, std::move(lock), std::move(task));
}

// ============================================================
// ⑥ DeviceManager 主体
// ============================================================
class DeviceManager : public QObject
{
    Q_OBJECT
public:
    explicit DeviceManager(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent),
          daq_(statusBar, this),
          ptz_(statusBar, this)
    {
        // 设备断联走 Qt signal——result 走 task.cb 直达发起方，不经 DM。
        // 直接订阅 Handle 已有的 connectionChanged 信号，多播能力天然支持
        // "DeviceBase + DM" 两个 slot 并存。AutoConnection 跨线程自动 queued，
        // 主线程上两个 slot 按 connect 顺序串行：DeviceBase 先走 finishRun
        // 停状态机 + 闪 null 给 task.cb；DM 后跑 lambda 清自己的弱锁。
        connect(&ptz_.handle(), &SerialHandle::connectionChanged,
                this, [this](bool connected) {
                    if (connected)
                        return;
                    if (auto p = ptzLock_.lock())
                        releaseLockPTZ(p);
                });
        connect(&daq_.handle(), &PcapHandle::connectionChanged,
                this, [this](bool connected) {
                    if (connected)
                        return;
                    if (auto p = daqLock_.lock())
                        releaseLockDAQ(p);
                });
    }

    // 析构时对仍存活的 Lock 走 releaseLock 清理：断开"DM 死后被外部
    // 残留 shared_ptr 误调 submitTask"的悬挂链路。正常架构下两个 weak
    // 此时已 expired（协程帧死在 base class 析构前），releaseLock 是 no-op；
    // 但若有调用方把 shared_ptr 偷出 RUNManager 寿命之外，这就是救命符。
    ~DeviceManager() override
    {
        if (auto p = ptzLock_.lock())
            releaseLockPTZ(p);
        if (auto p = daqLock_.lock())
            releaseLockDAQ(p);
    }

    // ── 拿锁（RAII shared_ptr）────────────────────────────
    // 拒绝条件：① 已被持有  ② 设备未连接
    [[nodiscard]] std::shared_ptr<PTZLock> tryLockPTZ()
    {
        if (!ptzLock_.expired())
            return nullptr;
        if (!ptz_.handle().isOpen())
            return nullptr;
        auto lock = std::make_shared<PTZLock>();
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
        daqLock_ = lock;
        return lock;
    }

    // ── 显式归还锁（内部验证：严格身份核对）────────────────
    // 不查 isOpen——断联场景下也要能清理。
    void releaseLockPTZ(const std::shared_ptr<PTZLock> &lock) noexcept
    {
        if (!isCurrentLock(lock.get()))
            return;
        ptzLock_.reset();
        ptz_.finishRun(nullptr);
    }
    void releaseLockDAQ(const std::shared_ptr<DAQLock> &lock) noexcept
    {
        if (!isCurrentLock(lock.get()))
            return;
        daqLock_.reset();
        daq_.finishRun(nullptr);
    }

    // ── 取消正在等待的协程（内部验证：严格身份核对）────────
    // 跟 release 同档：调用方必须能提供当前认可的 Lock 才能取消。
    // 不查 isOpen——断联触发的清理路径同样要能 cancel。
    void cancelPTZ(PTZLock *lock) noexcept
    {
        if (!isCurrentLock(lock))
            return;
        ptz_.finishRun(nullptr);
    }
    void cancelDAQ(DAQLock *lock) noexcept
    {
        if (!isCurrentLock(lock))
            return;
        daq_.finishRun(nullptr);
    }

    // ── 任务下发（外部验证：身份匹配 OR 空闲+连接）──────────
    [[nodiscard]] bool submitTask(std::shared_ptr<PTZTask> task, PTZLock *lock)
    {
        if (!canSubmitPTZ(lock))
            return false;
        return ptz_.startRun(std::move(task));
    }
    [[nodiscard]] bool submitTask(std::shared_ptr<DAQTask> task, DAQLock *lock)
    {
        if (!canSubmitDAQ(lock))
            return false;
        return daq_.startRun(std::move(task));
    }

    // ── Device 访问（const ref 即够）────────────────────
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }

protected:
    // ── 子类（RUNManager）可见的"当前锁"访问器 ────────────
    // 子类需要持锁去调 cancelXXX；这里给只读访问，防止子类乱改 weak。
    [[nodiscard]] std::shared_ptr<PTZLock> currentPTZLock() const noexcept
    {
        return ptzLock_.lock();
    }
    [[nodiscard]] std::shared_ptr<DAQLock> currentDAQLock() const noexcept
    {
        return daqLock_.lock();
    }

private:
    // ── 身份鉴权（严格版，内部用）─────────────────────────
    // weak.lock().get() == p 一句话覆盖三种情况：
    //   · 同时 null（DM 空闲 + 调用方传 nullptr）→ 通过
    //   · 同时非 null 且相等                     → 通过
    //   · 任何不符                               → 拒绝
    [[nodiscard]] bool isCurrentLock(const PTZLock *p) const noexcept
    {
        return ptzLock_.lock().get() == p;
    }
    [[nodiscard]] bool isCurrentLock(const DAQLock *p) const noexcept
    {
        return daqLock_.lock().get() == p;
    }

    // ── submit 准入（外部用：身份匹配 OR DM 空闲 + 设备已连）──
    // 后半句的 isOpen 跟 tryLockXXX 的入口检查对齐：裸路径只在设备能
    // 接收指令时放行。"已持锁"路径不再查 isOpen（断联会让 startRun 这一
    // 层兜底返 false，task.cb 会拿到 nullptr）。
    [[nodiscard]] bool canSubmitPTZ(const PTZLock *p) const noexcept
    {
        return isCurrentLock(p) || (ptzLock_.expired() && ptz_.handle().isOpen());
    }
    [[nodiscard]] bool canSubmitDAQ(const DAQLock *p) const noexcept
    {
        return isCurrentLock(p) || (daqLock_.expired() && daq_.handle().isOpen());
    }

    PcapDevice daq_;
    SerialDevice ptz_;

    std::weak_ptr<PTZLock> ptzLock_;
    std::weak_ptr<DAQLock> daqLock_;
};
