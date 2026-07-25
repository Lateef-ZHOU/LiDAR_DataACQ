#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QByteArray>
#include <QObject>
#include <QTimer>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器三家。
// 把设备栈的寿命形状 API 翻译成 `co_await RunAwaiter{dev, spec}` 一行；面向调用方
// （驱动一台设备），对编排零认知——RUNManager 只是第一个消费者。
// 等待器只管**一次**等待：各自带超时表、交三态结局（Ready / Timeout / Aborted）；重试环
// （原看门狗职责）上交协程体——局部循环按结局 break / continue / co_return，重发 = 重新
// co_await。三家（TryLock / SleepAwaiter / RunAwaiter）此刻各自独立、暂不共享基类（写实后
// 待重抽骨架，共同形状见下方约定注）。
//
// 三方分工（关键：谁触发 resume 的对象必须活得比 resume 久）：
//   · 等待器（co_await 临时量）——各自持挂起骨架 / 超时表 / 结局记账；取消函数（加强版
//     lambda，嵌套即成员）强份额唯一住等待器，亡即注销（寿命事实）；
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
        // 当前等待的取消函数 std::function<void()>；促调 = 弱促升取消函数，等待器亡则
        // 静默）。[仅主]
        std::shared_ptr<DeviceLock> cancel_;

        // 试锁：局部造令牌、逐台试锁——失败路 return 即局部令牌析构，已锁部分 weak 当场
        // 过期自动结清（lockMatches "过期 ≡ 空"，零通知）；全员成功才 move 入住 cancel_。
        // 名单收 vector 而非变参：TryLock 是具体非模板类，构造期即把设备族收成 DeviceBase&
        // 名单持有（reference_wrapper：读作引用、底下是指针，声明与调用点皆无裸 *），到此
        // 已是现成 vector。设备终存 weak，凭据隐转弱形流通。[仅主]
        bool acquire(const std::vector<std::reference_wrapper<DeviceBase>> &devs)
        {
            auto token = std::make_shared<DeviceLock>(); // 出生空槽（尚无等待；登记经 enterAwait 换弹）
            for (DeviceBase &d : devs)
                if (!d.tryLock(token))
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

        // 记/销"当前挂起的收尾动作"对称口（等待器 await_suspend / take 调用）：**令牌换弹**
        // ——登记 = 弱持取消函数（强份额唯一住等待器，亡即弱过期：注销亦是寿命事实）；
        // 未持锁（cancel_ 空）即不可打断——登记槽住令牌里，无锁本就无 drain 路径，如实静默。
        void enterAwait(std::weak_ptr<std::function<void()>> fn) noexcept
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
    // （取消函数置形开门、协程判取消形收尾 co_return，final_suspend 在干净栈上放锁）；
    // ② destroy 释放帧。
    // 本口是全栈唯一 destroy 站点（h_ 私有 const）——"destroy 只发生在 done 帧"系机制事实。
    ~DeviceCoro()
    {
        if (!h_.done())
            // 按值 promote（不可取引用）：本次促调会把协程一路跑到 final_suspend，那里
            // cancel_.reset() 正是本对象——份额持过整个调用才不会在自己体内被析构。
            if (const auto cancel = h_.promise().cancel_) // 空 = 未持锁（挂起 ⇒ 已过锁门 ⇒ 非空；判空为裸跑协程留门）
                (*cancel)(); // ① 优雅退出（收掉当前挂起的等待）
        h_.destroy();        // ② 释放帧
    }

    // 帧已结束（co_return 后停在 final_suspend）。"槽空闲"的另一半（判空）归包装持有者。
    [[nodiscard]] bool done() const { return h_.done(); }

private:
    const std::coroutine_handle<promise_type> h_; // 构造即持活帧，终身不换手
};

// ============================================================
// 一次等待的结局，只有三种（三个等待器共用，各自记账、await_resume 交出）：
//   Ready   — 外部把我唤醒了（数据收齐 / 交付）
//   Timeout — 表到点（等待器自己的超时表）
//   Aborted — 被打断（取消 / 断联），或压根没等成（没挂起成功）
// 协程照此三分支决定 break / continue / co_return。
// ============================================================
enum class WaitStatus
{
    Ready,
    Timeout,
    Aborted,
};

// ── 等待器三家（TryLock / SleepAwaiter / RunAwaiter）此刻各自独立、不共享基类：先把两个
//    真身（睡等 + 任务等）写实，重复自然浮现后再重抽公共骨架。共同形状暂靠约定、尚无类型
//    强制（下一步就抽它）：
//    · await_ready 恒 false——完成通道唯一，"本就无等待"走 await_suspend 返 false 支；
//    · 挂起必带表——不设无限期等待，到点必唤醒（TryLock 同步取果、从不挂起，是例外）；
//    · 取消函数（shared_ptr<std::function<void()>> = fire(Aborted)）强份额唯一住等待器、
//      弱交 promise 令牌：登记期 = 挂起存活期（等待器亡 → 弱过期 → 注销，寿命事实）；
//    · 结局三态编码：status_ 出生 Aborted（没等成）→ 挂起成功改写 Ready（**"外部唤醒"是
//      无记号之记号**：唯交付路不经等待器）→ fire 写 Timeout / Aborted；
//    · 促调即出栈：唤醒后不得再碰任何成员（协程可能同步恢复并把等待器一并带走），故先按值
//      promote 再促调。
//    · 拷贝 / 赋值 delete（co_await 全表达式临时量，不可搬运）。

// ============================================================
// TryLock — 递交设备名单、promise 试锁。协程体首行：
//   `if (!co_await TryLock{ptz_, daq_}) co_return false;`
// 败了自觉退出（已锁部分由局部令牌析构当场结清）；成了锁段 = 剩余整条协程，无手动释放口
// （放锁 = final_suspend 令牌自杀）。试锁是同步动作：await_suspend 取果即返 false 不挂起
// ——三家里唯一从不挂起者，无表、无取消登记、无结局枚举。
// ============================================================
class TryLock final
{
public:
    template <typename... Devs>
    explicit TryLock(Devs &...devs) : devs_{devs...} {} // 设备族收口成 DeviceBase& 名单

    bool await_ready() const noexcept { return false; }

    // 同步取锁，恒不挂起：取果落 ok_ 即走（径直落 await_resume，promise 零残留）。
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        ok_ = h.promise().acquire(devs_);
        return false;
    }

    [[nodiscard]] bool await_resume() const noexcept { return ok_; }

private:
    const std::vector<std::reference_wrapper<DeviceBase>> devs_;
    bool ok_ = false;
};

// ============================================================
// SleepAwaiter — 协程定时等待（可打断）：单发 QTimer 成员即表（帧亡表亡）。两条唤醒——
// 到点睡满 / 中途打断——汇进 fire（停表 → 摘续体 → 记结局 → 恢复），one-shot 仲裁在 take
// （谁先摘到续体谁恢复，后到摘空静默）。睡满 = Timeout（本等待器的"成功"就是超时）；被打断
// = Aborted；Ready 结构不可达（无人交付）。ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点
// = 让一轮）。
// ============================================================
class SleepAwaiter final
{
public:
    // 取消函数随本类同生同灭：构造即造，与"析构即销"对称——await_suspend 只做登记。
    // 打断路：停表 → 摘续体 → 记 Aborted → 恢复。std::function 非 one-shot 无妨——take() 的
    // one-shot 兜底幂等（第二次摘空即静默）。恢复即出栈，其后不碰任何成员。（本类恒挂起，
    // 故取消函数恒有用，init 期造零浪费——对仗 RunAwaiter 那家可拒收、故延到挂起成功再造。）
    explicit SleepAwaiter(const int ms)
        : ms_(ms),
          cancelFn_(std::make_shared<std::function<void()>>([this]
          {
              timer_.stop();
              if (const auto once = take()) { status_ = WaitStatus::Aborted; once.resume(); }
          }))
    {
    }
    SleepAwaiter(const SleepAwaiter &) = delete;
    SleepAwaiter &operator=(const SleepAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        h_ = h;
        h.promise().enterAwait(cancelFn_); // 登记（每次挂起；令牌持弱）
        // 到点睡满：单发表已自灭无需停 → 摘续体 → 记 Timeout → 恢复。context 默认为表自身
        // （帧亡表亡、无迟到回调）。
        timer_.setSingleShot(true);
        timer_.callOnTimeout([this]
        {
            if (const auto once = take()) { status_ = WaitStatus::Timeout; once.resume(); }
        });
        timer_.start(ms_ > 0 ? ms_ : 0);
        return true;
    }

    [[nodiscard]] WaitStatus await_resume() const noexcept { return status_; } // 结局已由唤醒 lambda 记好

private:
    // one-shot 摘取 + 注销取消登记（弃强 = 取消函数死，令牌里的弱当场过期）：两条唤醒
    // （到点 / 打断）共用它做一次性仲裁——谁先摘到续体谁恢复，后到摘空静默。
    [[nodiscard]] std::coroutine_handle<DeviceCoro::promise_type> take() noexcept
    {
        const auto once = std::exchange(h_, {});
        if (once)
        {
            cancelFn_.reset();
            once.promise().exitAwait();
        }
        return once;
    }

    const int ms_;
    QTimer timer_;                                        // [仅主] 成员即表：帧亡表亡（挂起期恒活）
    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽
    std::shared_ptr<std::function<void()>> cancelFn_;     // 取消函数强份额（唯一住这——令牌只持弱）
    WaitStatus status_ = WaitStatus::Aborted;             // 出生态 = 没等成；唤醒 lambda 改写（Ready 不可达）
};

// RunAwaiter 的结果 = 结局 + 成品。
struct RunResult
{
    WaitStatus status;
    QByteArray frame; // 仅 Ready 有料：非交付路桩未摘、worker 可能仍在喂，绝不取件
};

// ============================================================
// RunAwaiter<DeviceT> — 单设备"一次运行"的经办人（规格进、结果出）：上桩 + 下发启动命令
// + 超时表 + 撤除全住本类，**重试住协程**——超时如实上报，重来一轮 = 再 co_await 一次
// （新等待器 + 新规格，斗天生干净）：
//   while (true) {
//       const RunResult r = co_await RunAwaiter<XxxDevice>(dev, XxxSpec{...});
//       if (r.status == WaitStatus::Timeout) continue;      // 重来一轮
//       if (r.status != WaitStatus::Ready) co_return false; // 中止：不可重试
//       break;                                              // 齐（r.frame 是成品）
//   }
// run 本体强引用唯一住 rs_（创建权亦在此），设备只存弱桩——等待器亡 → rs 亡 → 桩过期 →
// worker 下一包即 idle：取消 = 析构，设备零参与。
// **三路唤醒同门**：门 = rs 的 one-shot 捕获（区别于 SleepAwaiter——那家的仲裁在自家续体
// 槽 h_，本家在 rs）。交付路 [worker 投弱促调] 直接进门恢复协程、不碰本类——"无记号即
// Ready"正是它的记号；表到点与打断两路经 fire 记好结局后进同一道门。谁先进门谁算，后到
// 打空静默。本类不留续体槽：resume 恒由 rs 的句柄发起；取消登记随等待器析构自然过期
// （唯挂起中可被取消，那时本类必在架，无需显式注销）。
// 撤除（停机命令）恰一次，落在 await_resume——"一次等待结束 ⇒ 设备回到静止"：协程无论
// break / continue / co_return 都不会漏下一台还在跑的设备。
// TODO(官邸 Spec 族落地)：调用点第二实参换 Spec 拼写。
// ============================================================
template <typename DeviceT>
class RunAwaiter final
{
public:
    using RunStateT = typename DeviceT::RunStateType; // 运行态型（设备导出）
    using SpecT = typename RunStateT::SpecType;       // 规格型（运行态反查）

    RunAwaiter(DeviceT &dev, SpecT spec) : dev_(dev), spec_(std::move(spec)) {}
    RunAwaiter(const RunAwaiter &) = delete;
    RunAwaiter &operator=(const RunAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    // 启动三拍：① 造 rs（捕获 = 本协程句柄，促调即唤醒；强份额唯一在 rs_，寿命 = 挂起期，
    // 规格 move 进去随它同生同灭）；② 上桩（弱形递交，鉴权在设备；败 = 拒收 [被占/未连]，
    // 结局停在出生态 Aborted）；③ 发启动命令——桩先就位、命令后发（响应头包零丢窗；发败即
    // return false 不挂起，等待器随全表达式析构 → rs 亡 → 桩自动过期，零手工回滚）。
    // 挂起成功才记 Ready 默认结局 + 登记取消 + 起表。
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        auto &p = h.promise();
        rs_ = std::make_shared<RunStateT>(std::move(spec_), h);
        if (!dev_.start(rs_, p.cancel_))
        {
            rs_.reset(); // 拒收：不挂起、不登记、不起表（promise 零残留）
            return false;
        }
        if (!dev_.send(rs_->spec().buildStart())) // 发败 ≈ 设备没连接
            return false;                          // rs_ 仍在：await_resume 照发停机（也发不出去，无害）
        status_ = WaitStatus::Ready; // 无记号即交付（唯交付路不经本类）
        // 取消函数：非 one-shot 无妨——fire 的幂等由 rs 门兜底（第二次促调打空静默）。
        cancelFn_ = std::make_shared<std::function<void()>>([this] { fire(WaitStatus::Aborted); });
        p.enterAwait(cancelFn_);
        const int ms = rs_->spec().timeoutMs();
        timer_.setSingleShot(true);
        timer_.callOnTimeout([this] { fire(WaitStatus::Timeout); }); // context 默认为表自身：帧亡表亡、无迟到回调
        timer_.start(ms > 0 ? ms : 0);
        return true;
    }

    [[nodiscard]] RunResult await_resume()
    {
        timer_.stop();
        if (!rs_) // 拒收：连 run 位都没占上——绝不下发停机（那台设备可能是别人的）
            return {status_, {}};
        // 撤除：停机命令。buildStop 只读规格 const 参数字段，与在飞 feed 并发安全（RunSpec
        // 字段纪律）；发败路必也发不出去，无害。
        dev_.send(rs_->spec().buildStop());
        if (status_ != WaitStatus::Ready)
            return {status_, {}}; // 超时 / 取消：桩未摘、worker 可能仍在喂，绝不取件
        return {status_, rs_->spec().takeFrame()};
    }

private:
    // 表到点 / 打断共用：停表 → 记结局 → 促恢复。促恢复走 rs 那道门（交付路也从那儿进——
    // 三路同门唯一仲裁，one-shot 在 rs 捕获上）。促调即出栈——先按值 promote，份额须持过整个
    // 调用（协程可能同步恢复并把本对象一并带走，成员 rs_ 在自己体内被析构即 UAF）。
    void fire(const WaitStatus s)
    {
        timer_.stop();
        status_ = s;
        const auto rs = rs_;
        (*rs)();
    }

    DeviceT &dev_;
    SpecT spec_;                                      // 待交给 rs 的规格：await_suspend move 出后即空壳，此后经 rs_->spec() 取用
    std::shared_ptr<RunStateT> rs_;                   // run 本体强引用（唯一）——设备弱桩观测
    QTimer timer_;                                    // [仅主] 超时表：成员即表，帧亡表亡（挂起期恒活）
    std::shared_ptr<std::function<void()>> cancelFn_; // 取消函数强份额（唯一住这——令牌只持弱）
    WaitStatus status_ = WaitStatus::Aborted;         // 出生态 = 没等成；挂起成功改写 Ready，fire 写 Timeout/Aborted
};
