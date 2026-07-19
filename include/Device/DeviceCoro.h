#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <utility>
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
//     恢复协程，用一次即丢弃续体）交给 Device::start、把收尾闭包填进 promise 的可变槽
//     （enterAwait）；恢复时从自己的交付槽取结果。不自我 resume、不管打断。
//   · promise（定制句柄，frame 寿命）—— **不持设备句柄**（2026-07-17 用户裁："我不想让协程
//     对象也参与到设备操作"）：持三件（二十六裁定形）——**可变槽 finishAwait_**（等待器每次
//     挂起前填"怎么收掉当前等待"）、**取消入口独苗闭包 cancel_**（内容 = 摘槽调之；原
//     promise::cancel() 薄转发已合并入闭包，锁收其 weak 份额 [十八裁]）、**per-run 锁 lock_**
//     （promise 出生自造、回调焊死——协程体经 SelfLock 取锁交 Locker 上锁）。**这与
//     dispatch_ + run_ 同一套路**：const 闭包一次注册永不换手，只换它读的可变槽。打断两源
//     殊途同归 cancel_：手动 stop（DeviceCoro::cancel）+ **设备扔锁**（锁 weak promote →
//     cancel_——取消桥，见 DeviceBase 的 DeviceLock 注）。打断的 resume 由设备 finishRun 摘出
//     恢复器完成，promise 是 durable 的，故全程无"resume 必须最后一句"踩踏。
//
// DeviceCoro 本身退化为纯协程寿命持有者（eager 启动 + ~DeviceCoro 拆帧 + isReady）。
// ============================================================
class DeviceCoro
{
public:
    struct promise_type
    {
        // finishAwait_：**可变槽**（原名 cancelFn_——二十六裁随撞名清理正名："收掉当前挂起的
        // 等待"）——每次挂起前由等待器填（RunAwaiter = {dev.finishRun(lock)}、SleepAwaiter =
        // 停表+摘续体；**盲调用**：本 promise 不知道对面是什么，只管调）。本槽即 DeviceBase
        // 公开纯虚 stop() 消亡的直接原因（类型擦除发生在闭包边界，共同基类不必背虚口）。
        // **十八裁盘查判免（不独苗化）**：其一从不被拷贝（enterAwait 移入、cancel_ exchange
        // 移出，全程独份）；其二即便拷了也无害——闭包体自带放重入（finishRun exchange 摘空
        // 即幂等），真 one-shot 态在设备槽 run_ 与独苗 Resumer 里、不在本槽。[仅主]。
        std::function<void()> finishAwait_;

        // cancel_：**取消入口 = 独苗闭包本体**（二十六裁：原 promise::cancel() 薄转发合并入此
        // ——"直接把 cancel 写成 lambda，其余调用者直接调 lambda 版本"[用户]；原名
        // onLockReleased_ 随之退休——它早已不只伺候锁：手动 stop 与设备扔锁殊途同归打这里）。
        // 内容 = 摘 finishAwait_ 槽调之。**exchange 即"检测 + 摘取"一体**（返回旧值，空即不调
        // ——空槽二次触发打空 no-op，结构不重入 [~Locker 出口那次通知正是打空的那一发]）；本
        // 槽 [仅主] 单线程，原子/CAS 无需也无从（compare_exchange 是 std::atomic 专属、
        // std::function 进不了 atomic——普通变量的"检测+换值"等价物就是这行 std::exchange
        // [用户问核账，二十六裁]）。**独苗 + 份额递交**（十八裁）：promise 唯一强持有，锁只收
        // weak 份额——promise 亡则闭包亡，晚到的通知 promote 空即静默；捕 this 安全 =
        // "独苗强引用在此，闭包寿命 = promise 寿命"。
        const std::shared_ptr<UniqueFn<void()>> cancel_ =
            std::make_shared<UniqueFn<void()>>([this]
            {
                if (const auto fn = std::exchange(finishAwait_, nullptr))
                    fn();
            });

        // lock_：**本协程的 per-run 锁——promise 出生即自造、回调焊死**（二十六裁："为何不直接
        // 让 DeviceCoro 自己创建 Lock？创建时就写好回调，然后拿出 Lock 尝试加锁设备"[用户]——
        // 原"lockCallback() 取回调 → Locker 造锁装回调"的取出-安装-放回三步消亡，出借口与
        // Locker 的造锁职责一并删）。协程体经 SelfLock 等待器取本锁交 Locker 上锁；强引用 =
        // promise（生）+ Locker（用）双持，寿命 = 协程帧——**一帧一锁即 per-run**（一次协程
        // 调用一次 run，不复用持久锁的语义不变）。
        const DeviceLockPtr lock_ = std::make_shared<DeviceLock>(cancel_);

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
        void enterAwait(std::function<void()> fn) noexcept { finishAwait_ = std::move(fn); }

        // （原 promise::cancel() 已随二十六裁合并进 cancel_ 闭包——薄转发不留；原
        //   lockCallback() 出借口随锁创建权移交 promise 消亡——SelfLock 直取 lock_。）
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

    // [主] 手动 stop 入口：协程槽的持有者（RUNManager / 型号模块）直接调 promise 的取消闭包
    //   cancel_（原 promise::cancel() 薄转发已合并进闭包 [二十六裁]——"其余想调用的也直接调
    //   lambda 版本"[用户]）。已结束 / 空协程 → no-op（闭包内 finishAwait_ 已空亦再兜一道）。
    void cancel()
    {
        if (h_ && !h_.done())
            (*h_.promise().cancel_)();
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
// SelfLock — 取本协程自带的 per-run 锁（**不挂起**的小等待器；原名 LockCallback——二十六裁
// 锁创建权移进 promise 后，取的东西从"回调"变成"锁本体"，名随实改）
//
// 为何要它：锁是 promise 的成员（出生自造、回调焊死），而**协程体够不到自己的 promise**，
// 偏偏 Locker 的构造就要它。故借 await_suspend 拿到句柄、取出锁份额、`return false` 不挂起
// ——`co_await` 在这儿只是**通道**，没有等待语义。（原"取回调 → Locker 造锁装回调"的
// 取出-安装-放回三步消亡——"看着像把回调取出来、安装上、再放回去"[用户]。）
//
// 协程体一行：`Locker locker(co_await SelfLock{}, ptz_, daq_);`
// ============================================================
struct SelfLock
{
    DeviceLockPtr lock;

    bool await_ready() const noexcept { return false; }
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h) noexcept
    {
        lock = h.promise().lock_; // 拷的是份额（强引用 = promise + 即将入住的 Locker 双持）
        return false;             // 不挂起，径直落 await_resume
    }
    DeviceLockPtr await_resume() noexcept { return std::move(lock); }
};

// ============================================================
// SleepAwaiter — 可打断的协程定时等待（2026-07-19 二十四裁：Sleep 伪设备整族退役的继任）
//
// 出身：当年为"协程裸睡无法接受外部打断"造了一整族伪设备（SleepParams/Conn/Handle/Device/
// 官邸/词典六件套 + worker 线程 + cv 截止表）——用户复盘"**用力过猛了**"：真正被消费的机能
// 只有"可打断的到点恢复"，而那就是两个 lambda 的事 [用户设计]：
//   · **到点路径**：await_suspend 起单发 QTimer（等待器活在协程帧里，寿命覆盖挂起期——
//     **成员即表**），timeout 摘续体恢复协程；
//   · **打断路径**：挂起前把"停表 + 摘续体恢复"填进 promise 的 finishAwait_ 槽（与
//     RunAwaiter 的 {dev.finishRun(lock)} 同槽同位），手动 stop / 设备扔锁殊途同归打 promise
//     的 cancel_ 闭包即到这里。
// 伪设备白得的其余机能对定时等待全是空转（锁组里它从不被单独竞争、连接永不失败、看门狗是
// 给表看表），一并退役；Locker 组随之缩为真设备组。
//
// 线程模型：全程 [主]——协程在主线程挂起/恢复，QTimer 亲和主线程，cancel 两源（stop 按钮 /
// releaseLock 级联）皆主线程 ⇒ 续体槽 h_ 普通成员，one-shot 用裸 exchange（同 RunAwaiter
// 恢复器纪律，无需原子）。两路互斥：打断路**先停表再摘续体**（同线程，停后必无迟到
// timeout）；到点后迟来的 cancel 摘到空续体即 no-op（cancel_ 闭包的 exchange 一次性 + 本
// 槽 exchange 双保险）。协程帧亡后锁回调打不进来（十八裁：cancel_ 独苗随 promise 亡，锁
// weak promote 空即静默）；帧亡表亡（成员），无迟到回调（connect receiver = 表自身）。
// ============================================================
class SleepAwaiter
{
public:
    explicit SleepAwaiter(const int ms) : ms_(ms) {}

    // ms ≤ 0：无可等——不挂起，按"睡满"直落 await_resume。
    [[nodiscard]] bool await_ready() const noexcept { return ms_ <= 0; }

    void await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        h_ = h;
        // 打断路径（填 promise 可变槽 finishAwait_）：停表 + 摘续体唤醒——canceled 申告。
        h.promise().enterAwait([this]
        {
            timer_.stop(); // 同线程先停表：此后必无迟到 timeout
            if (const auto once = std::exchange(h_, {}))
            {
                canceled_ = true;
                once.resume();
            }
        });
        // 到点路径：单发表，触发即摘续体唤醒（timeout 只在事件循环转动时派发——本函数返回、
        // 协程真挂起之后，无"未挂起先唤醒"竞态）。
        timer_.setSingleShot(true);
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this]
        {
            if (const auto once = std::exchange(h_, {}))
                once.resume();
        });
        timer_.start(ms_);
    }

    // true = 睡满到点，false = 被打断（对齐 RunAwaiter"空 = 取消"的判形，协程据此 co_return）。
    [[nodiscard]] bool await_resume() const noexcept { return !canceled_; }

private:
    const int ms_;
    QTimer timer_;                                        // 成员即表：帧亡表亡，pending timeout 随析构自撤
    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽（两路唤醒共用，exchange 摘取）
    bool canceled_ = false;
};

// ============================================================
// RunAwaiter<DeviceT> — 等待器（meta 进、成果出；"meta+回调再包一层就是变相 Task"——
// RunState 已随用户裁决拆散，设备直接收 shared<const MetaT> + one-shot 恢复器 + 锁）
//
// 以 shared_ptr<const MetaT> 拥有 meta（唯一事实源）——**设备也持一份 shared**（2026-07-17
// 用户裁"RunState 里的 MetaT 不能是弱引用"）：原先设备只 weak 观测，指望"协程亡 → promote
// 失败 → 静默丢弃"当保险，但那条路走不到（cancel-before-destroy 铁律 ⇒ 协程销毁前必先收 run
// 摘空槽 ⇒ 设备手里根本不会剩下一个指向已亡协程的 rs）。meta 是 const 的，两家共持无碍。
//
// **纯桥接（四十续瘦身：主动知识与看门狗回迁设备层——启动/停机命令由 Device::start
// 从 build 口就地衍生、看门狗 QTimer 常驻 Device 成员）**：本类只做三件事——持股 meta、
// 就地成形恢复器、把三样递给 Device::start。原"构造期衍生 + 自持 timer"的整套代持职责
// 消亡（"给 Device 继承一个类……buildStart 和 buildStop 也弄到继承类里"[用户]）。
//
// 恢复器是 await_suspend 就地成形的 **one-shot** lambda：捕获等待器（this）与续体（h），
// 执行体"向等待器交付槽提交数据、向句柄恢复协程"，**用一次即 exchange 丢弃续体**（半程
// 特效：幂等是闭包自身性质，谁重复调都打空）——恢复机制不出机制层（官邸/子类只见 meta
// 纯数据）。**闭包装进独苗 Resumer、以 shared_ptr 递交**（2026-07-18 十七裁："罪在回调"——
// std::function 拷贝即拷贝闭包，捕获的 h 与 exchange 位分裂成两份独立 one-shot [看门狗换
// RunState 载体拷 onDone 即案发]；禁拷贝 + 份额递交后新旧载体共享同一只闭包，双 resume
// 类型上不可能。另案"h 作静态"被否 [用户]：同类型等待器全局只许一个挂起——多卡扇出即撞死）。
// 捕获 this 安全：Awaiter 是 co_await 全表达式临时量，寿命覆盖挂起到 resume
// 完成。不自我 resume、不管打断——打断落在 promise（收尾闭包 + cancel）。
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
        // promise 记"本次挂起怎么收尾"——**盲调用闭包**（它对设备零认知）。
        // 打的是**带锁校验的公开口 finishRun(lock)**，与紧接着那句 start(…, lock) 对称：
        // 持锁者开 run、持锁者收 run。**不再上溯 DeviceBase***——原先那次 static_cast 是为了
        // 够到公开纯虚 stop()，而本类手里 DeviceT 是现成的具体类型，直接打；那个纯虚遂消亡。
        // 锁按值捕（本闭包活在 promise 里，可能长过本临时等待器）：这份份额与 promise::lock_
        // 同源同寿——二十六裁后锁本就随协程帧亡（promise 持股），闭包多持一份不改任何不变量
        // （用毕被 cancel_ exchange 掉、或被下一次 enterAwait 顶替、或随帧亡——三路皆收）。
        h.promise().enterAwait([dev = &dev_, lock = lock_] { dev->finishRun(lock); });
        // start 失败 → 返回 false 不挂起，协程径直进 await_resume 取空（交付槽为空）。
        // 主动知识衍生与看门狗上表都在设备层 start 体内（四十续回迁）。
        return dev_.start(
            meta_, // 拷 shared 给设备（两家共持同一个 const 原件——唯一事实源，零拷贝）
            std::make_shared<Resumer>([this, h](FramePtr frame) mutable
            {
                if (const auto once = std::exchange(h, {})) // one-shot：用一次即丢弃续体（独苗闭包，此位仅一份）
                {
                    result_ = std::move(frame); // 向等待器提交数据
                    once.resume();              // 向句柄恢复协程
                }
            }), // 独苗闭包 + 份额递交（十七裁）——设备侧换 RunState 载体拷的是份额，不裂 one-shot
            lock_);
    }

    // 交付成果 FramePtr（shared<const>）：官邸 onRX 的判齐帧（它自己那份处理/保存管线已在
    // 判齐当场就地投出，与本通道各走各的），协程侧只读消费（判成败——空 = 取消/断联/超时）。
    [[nodiscard]] FramePtr await_resume() noexcept { return std::move(result_); }

private:
    DeviceT &dev_;
    const DeviceLockPtr lock_;                // 开 run 与收 run 的同一张凭据（start / finishRun 各用一次）
    const std::shared_ptr<const MetaT> meta_; // 唯一事实源（设备共持同一原件）
    FramePtr result_;                         // 交付槽（恢复器写、await_resume 取走）
};
