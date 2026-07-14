#pragma once
#include <coroutine>
#include <memory>
#include <utility>
#include <QList>
#include <QObject>
#include <QTimer>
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
//   · promise（定制句柄，frame 寿命）—— 只持"当前设备 currentDevice_"，打断时 cancel()
//     → currentDevice_->stop()（内部 finishRun）。触发源仅剩手动 stop（DeviceCoro::cancel）
//     ——断联经锁的取消桥已随三层分离处决（Session 重连内政化、对上透明，数据断流由
//     awaiter 看门狗超时兜底），promise 不再登记锁。打断的 resume 由设备 finishRun 摘出
//     恢复器完成，promise 是 durable 的，故全程无"resume 必须最后一句"踩踏。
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

        // 记"当前挂起所在设备"（原第二职责"登记锁上的取消回调"随取消桥处决删除——锁
        // 退化纯互斥令牌，enterAwait 单参化）。
        void enterAwait(DeviceBase *dev) noexcept { currentDevice_ = dev; }

        // 打断入口：手动 stop 经 DeviceCoro::cancel 汇到这——停当前设备。dev->stop 内部
        // finishRun → 恢复器把 null 闪回挂起的 await。本函数在 durable 的 promise 上，
        // resume 后安全返回。
        //
        // 清在前、发在后（与 finishRun 同构）：先 exchange 摘掉 currentDevice_，再
        // dispatch——二次触发打进空槽 no-op，结构上不重入。
        void cancel() noexcept
        {
            if (auto *dev = std::exchange(currentDevice_, nullptr))
                dev->stop();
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
// RunAwaiter<DeviceT> — 等待器（meta 进、收集器出；"meta+回调再包一层就是变相 Task"——
// RunState 已随用户裁决拆散，设备直接收 shared<const MetaT> + 主动知识 + one-shot 恢复器）
//
// 以 shared_ptr<const MetaT> 拥有 meta（唯一事实源）——设备 cachedMeta_ 以 weak 观测，
// shared 引用计数就是存活信号：全亡则设备 weak 过期，promote 失败即不碰已亡协程，无需
// disarm（协程体可**另持**一份 shared 到投帧处——帧内局部随帧同生死，信号仍忠实）。
//
// **主动知识住本层（2026-07-14"把 build 命令上交给 DeviceCoro"——设备状态机拒绝主动发
// 指令，三虚 Hook 处决）**：构造期从设备公开 build 口现场衍生{启动命令, 停机命令, 看门狗
// 时长}（虚 = 族基通路，实现在官邸；纯函数同 meta 同输出），await_suspend 把前两样随
// Device::start 递回设备（commands 即发即弃、stopCommands 落地到取消路径），**看门狗 QTimer
// 自持**：submit 成功起表，超时打设备公开口 timeout() = 取消本次 run（协程拿 null，超时
// 与取消不再分辨——收集器家族处决后无 isComplete 载体，删减令下的有意让渡）；重试权归
// 协程体（原"看门狗无限重发"语义随之改为"超时即本次 run 失败"——超时重试 = 协程重新
// co_await 全新 run；真机若需自动重试，协程体加循环）。timer 是 awaiter 成员：主线程
// 构造/析构，寿命恒 ⊆ 挂起期——resume 后随全表达式析构自停，迟到 fire 打空状态机 no-op
// （幂等自证，误杀新 run 不可能：fire 前 timer 已亡）。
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
    // 主动知识构造期衍生（meta 非空是调用面纪律——现役调用点全为就地构造上抬）。
    RunAwaiter(DeviceT &dev, DeviceLockPtr lock, std::shared_ptr<const MetaT> meta)
        : dev_(dev), lock_(std::move(lock)), meta_(std::move(meta)),
          commands_(dev_.buildCommands(*meta_)), stopCommands_(dev_.buildStopCommand()),
          durationMs_(dev_.expectedDurationMs(*meta_))
    {
        timer_.setSingleShot(true);
        // 看门狗超时 → 设备公开口 timeout()（在架判据幂等）。context = timer_ 自身（同生
        // 同灭断连）；[this] 捕获安全——timer_ 是本 awaiter 成员，寿命恒 ⊆ awaiter。
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] { dev_.timeout(); });
    }

    // 便捷构造：值语义 meta 就地上抬（协程不留原件的场合——Serial 指向 / 沉降等待）。
    RunAwaiter(DeviceT &dev, DeviceLockPtr lock, MetaT meta)
        : RunAwaiter(dev, std::move(lock), std::make_shared<const MetaT>(std::move(meta))) {}

    RunAwaiter(const RunAwaiter &) = delete;
    RunAwaiter &operator=(const RunAwaiter &) = delete;

    bool await_ready() noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h) noexcept
    {
        h.promise().enterAwait(&dev_); // promise 记当前设备（锁登记已随取消桥处决）
        // start 失败 → 返回 false 不挂起，协程径直进 await_resume 取空（交付槽为空）。
        // 主动知识随行递回设备；看门狗自持——start 成功才起表。
        const bool submitted = dev_.start(
            meta_, // 拷 shared 给设备 weak 观测（本 Awaiter 仍持股——存活信号）
            commands_, stopCommands_,
            [this, h](FramePtr frame) mutable
            {
                if (const auto once = std::exchange(h, {})) // one-shot：用一次即丢弃续体
                {
                    result_ = std::move(frame); // 向等待器提交数据
                    once.resume();              // 向句柄恢复协程
                }
            },
            lock_);
        if (submitted)
            timer_.start(durationMs_);
        return submitted;
    }

    // 交付成果 FramePtr（shared<const>）：与设备数据链路钩子（consumeData——处理/保存管线）
    // 共享判齐帧，协程侧只读消费（判成败——空 = 取消/断联/超时）。
    [[nodiscard]] FramePtr await_resume() noexcept
    {
        timer_.stop(); // 撤表（意图声明；resume 栈内 fire 本就不可能，析构亦自停）
        return std::move(result_);
    }

private:
    DeviceT &dev_;
    const DeviceLockPtr lock_;
    const std::shared_ptr<const MetaT> meta_; // 持股唯一事实源 = 存活信号（设备只 weak 观测）
    const QList<QByteArray> commands_;        // 启动命令（构造期公开口衍生；submit 递回即弃）
    const QList<QByteArray> stopCommands_;    // 停机命令（同上；设备落地到取消路径）
    const int durationMs_;                    // 看门狗时长（构造期公开口衍生）
    QTimer timer_;                            // 看门狗（自持：主线程成员，寿命 ⊆ 挂起期）
    FramePtr result_;                         // 交付槽（恢复器写、await_resume 取走）
};
