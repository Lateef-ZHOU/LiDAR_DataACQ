#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <utility>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock / DeviceLockPtr + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器（promise 担纲执行上下文）
//
// 定位：设备栈原生 API 是回调形状的（Device::start 收规格+恢复器，完成时 finishRun→
// 摘出恢复器触发恢复）——本文件把它翻译成 `co_await RunAwaiter{dev, lock, meta}`
// 一行，是 Device 给**调用方**的官方语法糖，与契约同住 Device/ 根：契约面向派生方
// （做一台设备），本件面向调用方（驱动一台设备）。对编排零认知——RUNManager 只是第一个
// 消费者，型号模块（设备自测试协程）等任何上层同样可用。
//
// 命名说明：DeviceCoro（原名 RunCoro，2026-07-06 随出栈改名）是"一次驱动设备的协程"的
// 返回类型（协程句柄 + promise 上下文），与"单台设备一次 I/O 运行"是两层东西，勿混。
//
// 三方分工（关键在于"谁触发 resume 的对象必须活得比 resume 久"）：
//   · RunAwaiter（co_await 临时量，resume 期间即析构）—— 挂起时把协程给的
//     shared<const MetaT>（唯一事实源，Awaiter 持股=存活信号、设备只 weak 观测）与
//     就地成形的 **one-shot 恢复器 lambda**（捕获等待器与续体：向等待器提交数据、向句柄
//     恢复协程，用一次即丢弃续体）交给 Device::start、把"当前设备"交给 promise；恢复时
//     从自己的交付槽取结果。不自我 resume、不管打断。
//   · promise（定制句柄，frame 寿命）—— **不持设备句柄**（2026-07-17 用户裁："我不想让协程
//     对象也参与到设备操作"）：只持一个**盲调用**的收尾闭包 cancelFn_（lambdaB，可变槽），
//     由等待器每次挂起前填成 {dev.stop()}；另有 const 成员闭包 onLockReleased_（lambdaA），
//     内容就是调 lambdaB，Locker 构造时一次性注册给锁。**这与 dispatch_ + run_ 同一套路**：
//     const 闭包一次注册永不换手，只换它读的可变槽。打断两源：手动 stop（DeviceCoro::cancel）
//     + **设备扔锁**（锁回调 → lambdaA → lambdaB——取消桥的新形态，见 DeviceBase 的 DeviceLock
//     注）。打断的 resume 由设备 finishRun 摘出恢复器完成，promise 是 durable 的，故全程无
//     "resume 必须最后一句"踩踏。
//
// DeviceCoro 本身退化为纯协程寿命持有者（eager 启动 + ~DeviceCoro 拆帧 + isReady）。
// ============================================================
class DeviceCoro
{
public:
    struct promise_type
    {
        // lambdaB：**可变槽**——每次挂起前由等待器填成 {dev.stop()}（cancel 的**盲调用**版本：
        // 本 promise 不知道对面是什么，只管调）。原 `DeviceBase *currentDevice_` 的继任。
        std::function<void()> cancelFn_;
        // lambdaA：**const 成员闭包**——内容就是调 lambdaB；Locker 构造时一次性注册给锁，
        // 设备扔锁即经它回头收本协程当前在等的那个 run。捕获 this 安全：promise 是 durable 的。
        const std::function<void()> onLockReleased_ = [this] { cancel(); };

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

        // 记"当前挂起的收尾动作"（等待器每次挂起前塞——原 enterAwait(DeviceBase*) 的继任：
        // 句柄换成盲调用闭包，promise 遂对设备零认知）。
        void enterAwait(std::function<void()> cancelFn) noexcept { cancelFn_ = std::move(cancelFn); }

        // 打断入口：手动 stop（DeviceCoro::cancel）与设备扔锁（锁回调 → lambdaA）都汇到这
        // ——闭包内部即 dev.stop() → finishRun → 恢复器把 null 闪回挂起的 await。本函数在
        // durable 的 promise 上，resume 后安全返回。
        //
        // 清在前、发在后（与 finishRun 同构）：先 exchange 摘掉 lambdaB，再调——二次触发
        // 打进空槽 no-op，结构上不重入（~Locker 出口那次通知正是打空的那一发）。
        void cancel() noexcept
        {
            if (const auto fn = std::exchange(cancelFn_, nullptr))
                fn();
        }

        // 锁回调（lambdaA）出借——**协程体够不到自己的 promise**，故由 LockCallback 等待器
        // 取出来交给 Locker 的构造。
        [[nodiscard]] const std::function<void()> &lockCallback() const noexcept { return onLockReleased_; }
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
    //   → no-op（promise.cancel 内 cancelFn_ 已空亦再兜一道）。
    void cancel()
    {
        if (h_ && !h_.done())
            h_.promise().cancel();
    }

private:
    // 拆帧两拍（析构 / 移动赋值共用）：① 未结束先 cancel 让协程优雅退出到 co_return
    //   （finishRun 给设备发停机命令、摘出恢复器用掉、~Locker 在干净栈上放锁）；② 内建
    //   h.destroy() 释放帧。
    // 顺序铁律：cancel 必须在 h.destroy() 之前——挂起协程直接 destroy 会把设备单槽里遗留
    //   的恢复器（捕获本续体）晾成悬垂：稍后看门狗超时/新 run 顶替触发 finishRun 时
    //   resume 已毁句柄 = UB。先 cancel 让 finishRun 当场摘出恢复器并用掉（one-shot），
    //   设备侧不再残留对本帧的引用。
    void teardown() noexcept
    {
        cancel(); // ① 优雅退出（done / 空 → no-op）
        if (h_)
            h_.destroy(); // ② 释放帧
    }

    std::coroutine_handle<promise_type> h_{}; // 默认空；移动时被摘走/置空
};

// ============================================================
// LockCallback — 取本协程的锁回调（**不挂起**的小等待器）
//
// 为何要它：锁回调（lambdaA）是 promise 的成员，而**协程体够不到自己的 promise**，偏偏
// Locker 的构造就要它。故借 await_suspend 拿到句柄、取出回调、`return false` 不挂起——
// `co_await` 在这儿只是**通道**，没有等待语义。
//
// 协程体一行：`Locker locker(co_await LockCallback{}, ptz_, daq_, sleep_);`
// ============================================================
struct LockCallback
{
    std::function<void()> cb;

    bool await_ready() const noexcept { return false; }
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h) noexcept
    {
        cb = h.promise().lockCallback(); // 拷一份 const 闭包（它捕获的 promise 是 durable 的）
        return false;                    // 不挂起，径直落 await_resume
    }
    std::function<void()> await_resume() noexcept { return std::move(cb); }
};

// ============================================================
// RunAwaiter<DeviceT> — 等待器（meta 进、成果出；"meta+回调再包一层就是变相 Task"——
// RunState 已随用户裁决拆散，设备直接收 shared<const MetaT> + one-shot 恢复器 + 锁）
//
// 以 shared_ptr<const MetaT> 拥有 meta（唯一事实源）——设备 run_ 的 RunState::meta 以 weak 观测，
// shared 引用计数就是存活信号：全亡则设备 weak 过期，promote 失败即不碰已亡协程，无需
// disarm（协程体可**另持**一份 shared 到投帧处——帧内局部随帧同生死，信号仍忠实）。
//
// **纯桥接（四十续瘦身：主动知识与看门狗回迁设备层——启动/停机命令由 Device::start
// 从 build 口就地衍生、看门狗 QTimer 常驻 Device 成员）**：本类只做三件事——持股 meta、
// 就地成形恢复器、把三样递给 Device::start。原"构造期衍生 + 自持 timer"的整套代持职责
// 消亡（"给 Device 继承一个类……buildStart 和 buildStop 也弄到继承类里"[用户]）。
//
// 恢复器是 await_suspend 就地成形的 **one-shot** lambda：捕获等待器（this）与续体（h），
// 执行体"向等待器交付槽提交数据、向句柄恢复协程"，**用一次即 exchange 丢弃续体**（半程
// 特效：幂等是闭包自身性质，谁重复调都打空）——恢复机制不出机制层（官邸/子类只见 meta
// 纯数据）。捕获 this 安全：Awaiter 是 co_await 全表达式临时量，寿命覆盖挂起到 resume
// 完成。不自我 resume、不管打断——打断落在 promise（当前设备 + cancel）。
// ============================================================
template <typename DeviceT>
class RunAwaiter
{
public:
    using MetaT = typename DeviceT::MetaType;

    // 主构造：meta 以 shared<const> 入（协程要留原件到投帧处时用——同一对象零拷贝共享）。
    RunAwaiter(DeviceT &dev, DeviceLockPtr lock, std::shared_ptr<const MetaT> meta)
        : dev_(dev), lock_(std::move(lock)), meta_(std::move(meta))
    {
    }

    // 便捷构造：值语义 meta 就地上抬（协程不留原件的场合——Serial 指向 / 沉降等待）。
    RunAwaiter(DeviceT &dev, DeviceLockPtr lock, MetaT meta)
        : RunAwaiter(dev, std::move(lock), std::make_shared<const MetaT>(std::move(meta))) {}

    RunAwaiter(const RunAwaiter &) = delete;
    RunAwaiter &operator=(const RunAwaiter &) = delete;

    bool await_ready() noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h) noexcept
    {
        // promise 记"本次挂起怎么收尾"——**盲调用闭包**（它对设备零认知；上溯 DeviceBase*
        // 是因为 stop() 的公开面在那儿，Device 的 override 是私有的）。
        h.promise().enterAwait([dev = static_cast<DeviceBase *>(&dev_)] { dev->stop(); });
        // start 失败 → 返回 false 不挂起，协程径直进 await_resume 取空（交付槽为空）。
        // 主动知识衍生与看门狗上表都在设备层 start 体内（四十续回迁）。
        return dev_.start(
            meta_, // 拷 shared 给设备 weak 观测（本 Awaiter 仍持股——存活信号）
            [this, h](FramePtr frame) mutable
            {
                if (const auto once = std::exchange(h, {})) // one-shot：用一次即丢弃续体
                {
                    result_ = std::move(frame); // 向等待器提交数据
                    once.resume();              // 向句柄恢复协程
                }
            },
            lock_);
    }

    // 交付成果 FramePtr（shared<const>）：官邸 onRX 的判齐帧（它自己那份处理/保存管线已在
    // 判齐当场就地投出，与本通道各走各的），协程侧只读消费（判成败——空 = 取消/断联/超时）。
    [[nodiscard]] FramePtr await_resume() noexcept { return std::move(result_); }

private:
    DeviceT &dev_;
    const DeviceLockPtr lock_;
    const std::shared_ptr<const MetaT> meta_; // 持股唯一事实源 = 存活信号（设备只 weak 观测）
    FramePtr result_;                         // 交付槽（恢复器写、await_resume 取走）
};
