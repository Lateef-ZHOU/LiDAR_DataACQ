#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include <QObject>
#include <QTimer>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器族。
// 把设备栈的寿命形状 API 翻译成 `co_await RunAwaiter{dev, meta}` 一行；面向调用方
// （驱动一台设备），对编排零认知——RUNManager 只是第一个消费者。
//
// 三方分工（关键：谁触发 resume 的对象必须活得比 resume 久）：
//   · 等待器（AwaiterBase 族，co_await 临时量）——挂起骨架在族根定死；取消函数（加强版
//     lambda）强份额唯一住等待器，亡即注销（寿命事实）；
//   · promise——持取消入口兼锁令牌 cancel_（登记槽住其捕获：弱持当前等待的取消函数），
//     锁务收归自身；
//   · DeviceCoro——纯协程寿命持有者（eager 启动 + 析构唯一拆帧 + done）。
// ============================================================
class DeviceCoro
{
public:
    struct promise_type
    {
        // 取消入口，兼锁令牌（shared 壳 = 身份 + 寿命：控制块即 identity，设备
        // lockMatches 比对、weak 观测的就是它；壳亡即全设备 weak 同时过期 = 放锁）。
        // 持锁二态：空 = 未持锁，非空 = 持锁中——唯一赋值点 = acquire 全员成功路，
        // 唯一 reset 点 = final_suspend。内容 = DeviceLock（**登记槽即其捕获**：弱持
        // 当前等待的取消函数——原 std::function 登记槽成员死，全栈最后一个类型擦除
        // 闭包出清；促调 = 弱促升取消函数，等待器亡则静默）。[仅主]
        std::shared_ptr<DeviceLock> cancel_;

        // 试锁：局部造令牌、逐台试锁——失败路 return 即局部令牌析构，已锁部分 weak 当场
        // 过期自动结清（lockMatches "过期 ≡ 空"，零通知）；全员成功才 move 入住 cancel_。
        // 名单收 vector 而非变参：pack 过不了 onStart 虚关卡（虚函数不能是模板），
        // DeviceBase* 现成零开销擦除。设备终存 weak，凭据隐转弱形流通。[仅主]
        bool acquire(const std::vector<DeviceBase *> &devs)
        {
            auto token = std::make_shared<DeviceLock>(); // 出生空槽（尚无等待；登记经 enterAwait 换弹）
            for (auto *d : devs)
                if (!d->tryLock(token))
                    return false; // 局部令牌出作用域即亡：已锁部分自动过期释放
            cancel_ = std::move(token);
            return true;
        }

        // 仅协程机器调用（标准保证至多一次，序于 initial_suspend 之前）；铸出的是唯一
        // 拥有者（~DeviceCoro 拆帧）。body 是 complete-class 上下文，可直接按值返回。
        DeviceCoro get_return_object()
        {
            return DeviceCoro{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; } // eager：调用即跑试锁

        // 一切完成路径的必经点（正常 co_return / 取消恢复后 co_return / 异常吞掉 / 试锁
        // 失败早退），且晚于体内局部量析构——放锁点：令牌自杀（reset → 全设备 weak 同时
        // 过期即空闲，done 帧滞留不占设备；试锁失败路 cancel_ 本空，reset 为 no-op）。
        // 绕过路径（挂起中 destroy）殊途同归：帧亡 → cancel_ 亡 → weak 过期。
        std::suspend_always final_suspend() noexcept
        {
            cancel_.reset(); // 令牌自杀：放锁与取消入口同灭（全设备 weak 过期即空闲）
            return {};
        }
        void return_value(bool) noexcept {}    // 锁的释放不在此——final_suspend 全路径覆盖
        void unhandled_exception() noexcept {} // 协程体不抛；兜底吞掉（出口仍经 final_suspend）

        // 记/销"当前挂起的收尾动作"对称口（族根 await_suspend / take 专用）：**令牌换弹**
        // ——登记 = 弱持取消函数（强份额唯一住等待器，亡即弱过期：注销亦是寿命事实）；
        // 未持锁（cancel_ 空）即不可打断——登记槽住令牌里，无锁本就无 drain 路径，如实静默。
        void enterAwait(std::weak_ptr<UniqueFn<void>> fn) noexcept
        {
            if (cancel_)
                cancel_->rearm(std::move(fn));
        }
        void exitAwait() noexcept
        {
            if (cancel_)
                cancel_->rearm({});
        }
    };

    // 句柄持有者：不可拷不可动，五件特殊成员只手写析构。构造即持活帧（h_ const、无空态）
    // ——空/换/停的槽语义外包给持有方的 unique_ptr 包装：
    //   启动 slot.reset(new DeviceCoro(runXxx()))——同类型 prvalue 直构堆对象（保证省略、
    //     不经移动；make_unique 走转发必索 move 故不可用，裸 new 是刻意的）；
    //   停止 slot.reset()；空闲 = !slot || slot->done()（判空归消费端）。
    explicit DeviceCoro(std::coroutine_handle<promise_type> h) noexcept : h_(h) {}
    DeviceCoro(const DeviceCoro &) = delete;
    DeviceCoro &operator=(const DeviceCoro &) = delete;

    // 全类唯一手写逻辑，两拍且顺序铁律：① 未结束先打取消入口，让挂起中的等待器体面收场
    // （经 rs 交付口投空帧，final_suspend 在干净栈上放锁）；② destroy 释放帧。
    // 本口是全栈唯一 destroy 站点（h_ 私有 const）——"destroy 只发生在 done 帧"系机制事实。
    ~DeviceCoro()
    {
        if (!h_.done())
            if (const auto &cancel = h_.promise().cancel_) // 空 = 未持锁（挂起 ⇒ 已过锁门 ⇒ 非空；判空为裸跑协程留门）
                (*cancel)(); // ① 优雅退出（收掉当前挂起的等待）
        h_.destroy();        // ② 释放帧
    }

    // 帧已结束（co_return 后停在 final_suspend）。"槽空闲"的另一半（判空）归包装持有者。
    [[nodiscard]] bool done() const { return h_.done(); }

private:
    const std::coroutine_handle<promise_type> h_; // 构造即持活帧，终身不换手
};

// ============================================================
// AwaiterBase — 等待器族根：挂起骨架定死，具体等待器只填两个私有虚。
// await_suspend 三拍：① 存续体（h_，one-shot）；② onStart 启动（false = 不挂起——启动
// 失败或本就无等待，续体不留、promise 零残留）；③ 成功才登记打断路径。
// 登记期 = 挂起存活期（不变量）：登记在成功后；take 摘续体同时注销登记；排空摘出先于
// 调用——登记闭包捕等待器 this 安全。
// [仅主]：挂起/恢复/取消全在主线程 ⇒ 续体槽裸 exchange 即 one-shot；两路唤醒（到点·交付
// vs 取消）谁先摘到谁恢复，后到打空。await_ready 恒 false——完成通道唯一，"本就无等待"
// 一律走 onStart 返 false 支。析构 protected 非虚（co_await 全表达式临时量）。
// ============================================================
class AwaiterBase
{
public:
    bool await_ready() const noexcept { return false; }

    // 挂起协议共享正文（定死）。false = 不挂起。
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        h_ = h;
        if (!onStart(h.promise()))
        {
            h_ = {};      // 未挂起，续体不留
            return false; // 径直落 await_resume（未登记，promise 零残留）
        }
        cancelFn_ = std::make_shared<Cancel>(this); // 取消函数：强份额唯一住等待器——登记期 = 挂起存活期升格寿命事实
        h.promise().enterAwait(cancelFn_);          // 令牌换弹（shared→weak 隐转，递弱不保活）
        return true;
    }

    AwaiterBase(const AwaiterBase &) = delete;
    AwaiterBase &operator=(const AwaiterBase &) = delete;

protected:
    AwaiterBase() = default;
    ~AwaiterBase() = default;

    // one-shot 摘取（两路唤醒共用）：摘到续体即注销打断登记（弃强 = 取消函数死，令牌里
    // 的弱当场过期），空 = 已被另一路用掉。
    [[nodiscard]] std::coroutine_handle<DeviceCoro::promise_type> take() noexcept
    {
        const auto once = std::exchange(h_, {});
        if (once)
        {
            cancelFn_.reset();          // 注销即寿命事实（弱过期）
            once.promise().exitAwait(); // 令牌卸弹（弱已亡，卸掉留干净槽）
        }
        return once;
    }

private:
    virtual bool onStart(DeviceCoro::promise_type &promise) = 0;    // 启动等待；false = 不挂起（启动失败 / 本就无等待）
    virtual void onCanceled(DeviceCoro::promise_type &promise) = 0; // 打断路径（cancel_ 令牌 → 弱促升取消函数 → 此；等待器必存活）

    // 取消函数（加强版 lambda；嵌套即成员——族根私有虚 onCanceled 可达）：捕获 = 等待器
    // 指针，函数体 = 打进 onCanceled；one-shot（打断至多一发，晚到促调摘空静默）。
    class Cancel final : public UniqueFn<AwaiterBase *>
    {
    public:
        explicit Cancel(AwaiterBase *awaiter) : UniqueFn(awaiter, /*oneShot=*/true) {}

    private:
        void invoke(std::optional<AwaiterBase *> &awaiter) override
        {
            (*awaiter)->onCanceled((*awaiter)->h_.promise());
        }
    };

    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽
    std::shared_ptr<Cancel> cancelFn_; // 取消函数强份额（唯一住这——promise 令牌只持弱）
};

// ============================================================
// TryLock — 递交设备名单、promise 试锁。协程体首行：
//   `if (!co_await TryLock{ptz_, daq_}) co_return false;`
// 败了自觉退出（已锁部分由局部令牌析构当场结清）；成了锁段 = 剩余整条协程，无手动
// 释放口（放锁 = final_suspend 令牌自杀）。试锁是同步动作：onStart 取果恒返 false 不挂起
// ——族根"本就无等待"支的合法住户；onCanceled 结构不可达（永不挂起 ⇒ 永无登记）。
// ============================================================
class TryLock final : public AwaiterBase
{
public:
    template <typename... Devs>
    explicit TryLock(Devs &...devs) : devs_{&devs...} {} // 设备族引用收口成 DeviceBase* 名单

    [[nodiscard]] bool await_resume() const noexcept { return ok_; }

private:
    bool onStart(DeviceCoro::promise_type &p) override
    {
        ok_ = p.acquire(devs_);
        return false; // 恒不挂起：试锁是同步动作，取果即走
    }
    void onCanceled(DeviceCoro::promise_type &) override {} // 结构不可达：永不挂起 ⇒ 永无登记

    const std::vector<DeviceBase *> devs_;
    bool ok_ = false;
};

// ============================================================
// SleepAwaiter — 可打断的协程定时等待：到点路（单发 QTimer，成员即表——等待器活在
// 协程帧里，寿命覆盖挂起期）+ 打断路（先停表再摘续体——同线程，停后必无迟到 timeout）。
// 到点后迟来的 cancel 因 take 已注销登记，摘到空槽即静默。
// ============================================================
class SleepAwaiter final : public AwaiterBase
{
public:
    explicit SleepAwaiter(const int ms) : ms_(ms) {}

    // true = 睡满到点，false = 被打断（对齐 RunAwaiter"空 = 取消"的判形）。
    [[nodiscard]] bool await_resume() const noexcept { return !canceled_; }

private:
    // 到点路径：单发表，触发即摘续体唤醒（timeout 只在事件循环转动时派发——协程真挂起
    // 之后，无"未挂起先唤醒"竞态）。ms ≤ 0 无可等：走"本就无等待"支，按"睡满"直落。
    bool onStart(DeviceCoro::promise_type &) override
    {
        if (ms_ <= 0)
            return false; // 不挂起——睡满语义（canceled_ 保持 false）
        timer_.setSingleShot(true);
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this]
        {
            if (const auto once = take())
                once.resume();
        });
        timer_.start(ms_);
        return true;
    }

    // 打断路径：停表 + 摘续体唤醒——canceled 申告。
    void onCanceled(DeviceCoro::promise_type &) override
    {
        timer_.stop(); // 同线程先停表：此后必无迟到 timeout
        if (const auto once = take())
        {
            canceled_ = true;
            once.resume();
        }
    }

    const int ms_;
    QTimer timer_; // 成员即表：帧亡表亡，pending timeout 随析构自撤
    bool canceled_ = false;
};

// TODO(迁移中)：本等待器仍是旧词汇形（meta_ / dev_.buildStartCommands / DeviceT::RunState
// 值槽 / 带帧交付）——Device 层已迁新词汇（RunStateT / feed / 无参促调），本类随官邸
// Spec 族落地后改写：SpecT 入参；onStart 四拍（造 rs [捕获 = 协程句柄，from_promise 取]
// → 上桩 → send(spec().buildStart()) → 起表）；onTimeout 重建换桩（spec().rebuild() +
// 同句柄，零拆引信）；onCanceled 同门（canceled_ 置位 + (*rs_)()）；await_resume 编舞
// （take() 注销登记 → disengage → canceled_ 判形 → spec().takeFrame()）。
// ============================================================
// RunAwaiter<DeviceT> — 单设备等待器 = run 的全权经办人（meta 进、成果出）：启动命令
// 下发 + 看门狗重发 + 外围撤除全住本类。
// run 本体强引用唯一住 rs_（创建权亦在此），设备只存弱桩——等待器亡 → rs 亡 → 桩过期
// → worker 下一包即 idle：取消 = 析构，设备零参与。
// 交付一门：(*rs)(frame)——空帧即取消，交付与取消同门；续体首拍 disengage（停表 +
// 停机命令）——撤除先于恢复。看门狗表 = 成员（帧亡表亡；表活 ⇔ 等待器活 ⇔ run 在飞）。
// 鉴权凭据直取 p.cancel_（令牌即取消闭包；锁不出借）。
// ============================================================
template <typename DeviceT>
class RunAwaiter final : public AwaiterBase
{
public:
    using MetaT = typename DeviceT::MetaType;
    using RunStateT = typename DeviceT::RunState; // run 本体型（所有权人须具名）

    // 主构造：meta 以 shared<const> 入（协程要留原件时用——同一对象零拷贝共享）。
    RunAwaiter(DeviceT &dev, std::shared_ptr<const MetaT> meta)
        : dev_(dev), meta_(std::move(meta))
    {
    }

    // 便捷构造：值语义 meta 就地上抬（协程不留原件的场合——Serial 指向）。
    RunAwaiter(DeviceT &dev, MetaT meta)
        : RunAwaiter(dev, std::make_shared<const MetaT>(std::move(meta))) {}

    // 交付成果（等待器自存，帧经续体形参落 result_）。空帧 isEmpty = 取消/断联/拒收
    // （官邸自家处理/保存管线已在判齐当场就地投出，与本通道各走各的）。
    [[nodiscard]] QByteArray await_resume() noexcept
    {
        return std::move(result_); // 拒收/发败路本空
    }

private:
    // 启动五拍：① 造 rs（强份额唯一在 rs_，寿命 = 挂起期；meta 烘进 rs->run）；
    // ② dev.start 弱桩上架（rs_ / p.cancel_ 皆隐转弱；败 = 拒收 [被占/未连]，就地 reset
    //   不挂起）；③ 发启动命令——桩先就位、命令后发（响应头包零丢窗；发败 return false：
    //   等待器随全表达式析构 → rs 亡桩过期自动下架，零手工回滚）；④ 起表（receiver =
    //   表自身：帧亡表亡、无迟到回调）；⑤ 装续体：首拍 disengage 撤除先于恢复、次拍
    //   存果、末拍摘族根槽 resume。
    bool onStart(DeviceCoro::promise_type &p) override
    {
        rs_ = std::make_shared<RunStateT>(meta_);
        if (!dev_.start(rs_, p.cancel_))
        {
            rs_.reset(); // 拒收：不挂起（族根不留登记，promise 零残留）
            return false;
        }
        if (!dev_.send(dev_.buildStartCommands(meta_)))
            return false; // 发败（≈设备没连接）：等待器析构 → rs 亡 → 桩自动下架
        watchdog_.setSingleShot(true);
        QObject::connect(&watchdog_, &QTimer::timeout, &watchdog_, [this] { onTimeout(); });
        watchdog_.start(dev_.expectedDurationMs(meta_));
        rs_->resume_ = [this](const QByteArray frame)
        {
            disengage();                  // 停表 + 停机命令（正常交付与取消同门共用，恰一次）
            result_ = frame;              // 成果自存（await_resume 交出）
            if (const auto once = take()) // one-shot：族根槽摘取，同步注销打断登记
                once.resume();
        };
        return true;
    }

    // 打断路径：空帧走同一交付口 → 续体 disengage + resume——取消/断联路的停机命令随 run
    // 走（在飞 run 的等待器正认识那台设备；断联台自身的停机 send 必败无害）。
    void onCanceled(DeviceCoro::promise_type &) override { (*rs_)({}); }

    // 看门狗到点 = 重发（不是失败）：同 meta 重发 + 重新起表。重发流从头覆写、不清斗——
    // 判齐对重发的鲁棒性归官邸内政。rs_ 恒活（表活 ⇔ 等待器活）。
    // （挂账："发失败也起表"待裁——发失败即本轮重试链断，真断连由断联级联兜底。）
    void onTimeout()
    {
        dev_.send(dev_.buildStartCommands(meta_));
        watchdog_.start(dev_.expectedDurationMs(meta_));
    }

    // 外围撤除：停表 + 停机命令（恰一次由 resume_ 值槽 exchange 担保——两路唤醒同门）。
    void disengage()
    {
        watchdog_.stop();
        dev_.send(dev_.buildStopCommand());
    }

    DeviceT &dev_;
    const std::shared_ptr<const MetaT> meta_; // 唯一事实源（rs->run 共持同一原件；build 三口实参）
    std::shared_ptr<RunStateT> rs_;           // run 本体强引用（唯一）——设备弱桩观测
    QByteArray result_;                       // [仅主] 成果自存槽（续体形参落此）
    QTimer watchdog_;                         // [仅主] 重发表：成员即表，帧亡表亡（挂起期恒活）
};
