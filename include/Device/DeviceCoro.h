#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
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
// 等待器只管**一次**等待：各自带超时表、交结局枚举（Ready / Timeout / Aborted / Rejected）；重试
// 环（原看门狗职责）上交协程体——局部循环按结局 break / continue / co_return，重发 = 重新
// co_await。三家（TryLock / SleepAwaiter / RunAwaiter）此刻各自独立、暂不共享基类（写实后
// 待重抽骨架，共同形状见下方约定注）。
//
// 三方分工（关键：谁触发 resume 的对象必须活得比 resume 久）：
//   · 等待器（co_await 临时量）——各自持挂起骨架 / 超时表 / 结局记账 / 唤醒句柄 wake_（强份额
//     唯一住此，亡即注销：寿命事实）；打断 / 到点两支小灶 lambda 各弱持 wake_、投不同结局；
//   · promise——持锁令牌 lock_（DeviceLock：身份 + 取消入口，登记等待器现造的取消 lambda），
//     锁务收归自身；
//   · DeviceCoro——纯协程寿命持有者（eager 启动 + 析构唯一拆帧 + done）。
// ============================================================
class DeviceCoro
{
public:
    struct promise_type
    {
        // 锁令牌，兼取消入口（shared 壳 = 身份 + 寿命：控制块即 identity，设备 lockMatches
        // 比对、weak 观测的就是它；壳亡即全设备 weak 同时过期 = 放锁）。持锁二态：空 = 未持锁，
        // 非空 = 持锁中——唯一赋值点 = acquire 全员成功路，唯一 reset 点 = final_suspend。内容 =
        // DeviceLock（持等待器现造的取消 lambda；调锁 = 打断当前挂起的等待，弱持判存藏 lambda 内）。[仅主]
        std::shared_ptr<DeviceLock> lock_;

        // 试锁：局部造令牌、逐台试锁——失败路 return 即局部令牌析构，已锁部分 weak 当场
        // 过期自动结清（lockMatches "过期 ≡ 空"，零通知）；全员成功才 move 入住 lock_。
        // 名单收 vector 而非变参：TryLock 是具体非模板类，构造期即把设备族收成 DeviceBase&
        // 名单持有（reference_wrapper：读作引用、底下是指针，声明与调用点皆无裸 *），到此
        // 已是现成 vector。设备终存 weak，凭据隐转弱形流通。[仅主]
        bool acquire(const std::vector<std::reference_wrapper<DeviceBase>> &devs)
        {
            auto token = std::make_shared<DeviceLock>(); // 出生空槽（尚无等待；登记经 enterAwait 换弹）
            for (DeviceBase &d : devs)
                if (!d.tryLock(token))
                    return false; // 局部令牌出作用域即亡：已锁部分自动过期释放
            lock_ = std::move(token);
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
        // 过期即空闲，done 帧滞留不占设备；试锁失败路 lock_ 本空，reset 为 no-op）。
        // 绕过路径（挂起中 destroy）殊途同归：帧亡 → lock_ 亡 → weak 过期。
        std::suspend_always final_suspend() noexcept
        {
            lock_.reset(); // 令牌自杀：放锁与取消入口同灭（全设备 weak 过期即空闲）
            return {};
        }
        void return_value(bool) noexcept {}    // 锁的释放不在此——final_suspend 全路径覆盖
        void unhandled_exception() noexcept {} // 协程体不抛；兜底吞掉（出口仍经 final_suspend）

        // 登记当前挂起等待的取消 lambda（等待器 await_suspend 现造：内弱持 wake_、默认投 Aborted，
        // 与到点小灶同构、唯结局异）：**令牌换弹**——每 await 覆写，弱持判存藏 lambda 内（等待器亡 →
        // wake_ 亡 → 调锁静默）。未持锁（lock_ 空）即不可打断——无锁本就无 drain 路径，如实静默。
        void enterAwait(std::function<void()> cancel)
        {
            if (lock_)
                lock_->rearm(std::move(cancel));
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
            // lock_.reset() 正是本对象——份额持过整个调用才不会在自己体内被析构。
            if (const auto lock = h_.promise().lock_) // 空 = 未持锁（挂起 ⇒ 已过锁门 ⇒ 非空；判空为裸跑协程留门）
                (*lock)(); // ① 优雅退出（收掉当前挂起的等待）
        h_.destroy();      // ② 释放帧
    }

    // 帧已结束（co_return 后停在 final_suspend）。"槽空闲"的另一半（判空）归包装持有者。
    [[nodiscard]] bool done() const { return h_.done(); }

private:
    const std::coroutine_handle<promise_type> h_; // 构造即持活帧，终身不换手
};

// WaitStatus（一次等待的结局 Ready/Timeout/Aborted/Rejected）定义在 UniqueFn.h：令牌取消时要投
// Aborted，故住底座层，本文件经 include 链取用。协程照结局 break / continue / co_return。

// ── 等待器三家（TryLock / SleepAwaiter / RunAwaiter）此刻各自独立、不共享基类：先把两个
//    真身（睡等 + 任务等）写实，重复自然浮现后再重抽公共骨架。SleepAwaiter 与 RunAwaiter 的
//    唤醒机制已收敛同构（见各自类注），共同形状暂靠约定、尚无类型强制（下一步就抽它）：
//    · await_ready 恒 false——完成通道唯一，"本就无等待"走 await_suspend 返 false 支；
//    · 挂起必带表——不设无限期等待，到点必唤醒（TryLock 同步取果、从不挂起，是例外）；
//    · 唤醒句柄 wake_（shared，派发脸 WakeFn = function<void(WaitStatus, QByteArray)>，兼寿命哨兵、
//      随等待器亡）；打断 / 到点两支唤醒各走一支小灶 lambda（弱持 wake_、结局写死——打断投 Aborted
//      交令牌 rearm、到点投 Timeout 交 QTimer::callOnTimeout），**结构同构、唯结局异**。安全
//      （promote-or-silence）：等待器亡 → wake_ 亡 → 两路促调皆静默；
//    · 结局编码：status_ 出生态 = "没成"（Sleep 恒挂起 → Aborted 兜底不可达；Run 可拒收 →
//      Rejected）；挂起成功后由某条唤醒路写终值（交付投 Ready / 到点投 Timeout / 打断投 Aborted）；
//    · 促调即出栈：唤醒后不得再碰任何成员（协程可能同步恢复并把等待器一并带走），故先按值
//      promote 再促调（小灶 lambda 里 w.lock() 的 f、DeviceLock::operator() 的局部 f，皆此意）；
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
// SleepAwaiter — 协程定时等待（可打断）：单发 QTimer 成员即表（帧亡表亡）。
// 唤醒句柄 wake_ = shared<WakeFn>（无 collector、无 Device）：ctor 造 + 配表。打断 / 到点两支小灶
// lambda 各弱持 wake_、结局写死——**打断**投 Aborted（交令牌 rearm）、**到点**投 Timeout（交
// QTimer），结构同构唯结局异。安全 promote-or-silence：等待器亡 → wake_ 亡 → 两路促调皆静默；
// one-shot 仲裁在派发 lambda 内的 h_ exchange。
// 睡满 = Timeout（本等待器的"成功"就是超时）；被打断 = Aborted；Ready 结构不可达（无人交付）。
// 派发签名带 QByteArray 成品帧（与 RunAwaiter 共用 WakeFn 脸），本类无成品、恒忽略。
// ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点 = 让一轮）。
// ============================================================
class SleepAwaiter final
{
public:
    // wake_（派发 lambda：one-shot exchange 续体 + 记结局 + 恢复；恢复即出栈其后不碰成员，不停表
    // ——resume 同步把本类连表一并析构、绝无迟到 timeout）+ 表配置皆在 ctor 定死。
    explicit SleepAwaiter(const int ms)
        : ms_(ms),
          wake_(std::make_shared<WakeFn>([this](const WaitStatus s, QByteArray)
          {
              if (const auto once = std::exchange(h_, {})) { status_ = s; once.resume(); }
          }))
    {
        timer_.setSingleShot(true);
        // 到点小灶：弱持 wake_、投 Timeout（无成品帧 {}）。定时器不判存、Qt 连接自持随本类亡。
        timer_.callOnTimeout([w = std::weak_ptr(wake_)]
                             { if (const auto f = w.lock()) (*f)(WaitStatus::Timeout, {}); });
    }
    SleepAwaiter(const SleepAwaiter &) = delete;
    SleepAwaiter &operator=(const SleepAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        h_ = h;
        // 打断小灶：弱持 wake_、投 Aborted（无成品帧 {}）——与到点小灶同构、唯结局异，交令牌 rearm。
        h.promise().enterAwait([w = std::weak_ptr(wake_)]
                               { if (const auto f = w.lock()) (*f)(WaitStatus::Aborted, {}); });
        timer_.start(ms_ > 0 ? ms_ : 0); // 起表：到点 = wake_(Timeout)
        return true;
    }

    [[nodiscard]] WaitStatus await_resume() const noexcept { return status_; } // 结局由 wake_ 记好

private:
    const int ms_;
    QTimer timer_;                                        // [仅主] 成员即表：帧亡表亡（挂起期恒活）
    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽（派发 lambda 内 exchange 仲裁）
    std::shared_ptr<WakeFn> wake_;                        // 唤醒句柄（令牌/表弱持；无 collector）
    WaitStatus status_ = WaitStatus::Aborted;             // 出生态 = 没等成；wake_ 改写（Ready 不可达）
};

// RunAwaiter 的结果 = 结局 + 成品。
struct RunResult
{
    WaitStatus status;
    QByteArray frame; // 仅 Ready 有料：非交付路桩未摘、worker 可能仍在喂，绝不取件
};

// ============================================================
// RunAwaiter<DeviceT, SpecT> — 单设备"一次运行"的经办人（采集参数进、结果出）：上桩 + 下发
// 启动命令 + 超时表 + 撤除全住本类，**重试住协程**——超时如实上报，重来一轮 = 再 co_await 一
// 次（新等待器 + 新规格，收集器天生干净）：
//   while (true) {
//       const RunResult r = co_await RunAwaiter(dev, XxxSpec{...}); // CTAD 定 DeviceT/SpecT
//       if (r.status == WaitStatus::Timeout) continue;      // 重来一轮
//       if (r.status != WaitStatus::Ready) co_return false; // 中止（Aborted / Rejected）：不可重试
//       break;                                              // 齐（r.frame 是成品）
//   }
// 采集参数分家（见 UniqueFn.h）：等待器持 spec_（RunSpec：发 buildStart/buildStop、取 timeoutMs、
// makeCollector 现造收集器），wake_ 只是收集器句柄——wake 不碰命令 / 时限。
// 唤醒句柄 wake_ = shared<RunWake<Collector>>（RunWake : WakeFn + collector）：ctor 造（收集器由
// spec_.makeCollector 现造 + 派发 lambda）+ 配表。设备只存 weak<RunWake>——等待器亡 → wake_ 亡 →
// 桩过期 → worker 下一包即 idle：取消 = 析构，设备零参与。
// **三路唤醒同门**（门 = 派发 lambda 内 h_ exchange，one-shot）：交付路 [Device 主线程 takeFrame
// 掏帧、(*it)(Ready, frame)] / 表到点 [(*it)(Timeout, {})] / 打断 [令牌 (*it)(Aborted, {})]——谁
// 先 exchange 到续体谁恢复，后到打空静默。安全 promote-or-silence：等待器亡 → wake_ 亡 → 三路
// 弱持皆静默。**成品帧走派发**：Device 在主线程掏出塞进 result_，await_resume 读 result_、不再
// 自掏 collector（非 Ready 路派发收 {}，result_ 自然空）。
// **撤除口径：仅 Aborted 下发停机**（挂起中被打断 = 设备还在动，需喊停）——Ready 自然完成、
// Timeout 待协程重来一轮、Rejected 本不是我们的锁段，皆不停机。协程无论 break / continue /
// co_return 都不漏下一台还在跑的设备。
// TODO(官邸 Spec 族落地)：调用点现造具体 XxxSpec（含 makeCollector）；本模板已就位。
// ============================================================
template <typename DeviceT, RunSpecLike SpecT>
class RunAwaiter final
{
    // 收集器型由规格现场造（makeCollector 返回型）；句柄型随之定，且必须与设备导出的
    // RunWakeType 一致（否则 dev_.start 的弱桩型不匹配、编译期即拒——static_assert 给友好报错）。
    using CollectorT = std::remove_cvref_t<decltype(std::declval<const SpecT &>().makeCollector())>;
    using RunWakeT = RunWake<CollectorT>;
    static_assert(std::is_same_v<RunWakeT, typename DeviceT::RunWakeType>,
                  "RunAwaiter: spec.makeCollector() 的收集器型须与设备 RunWakeType 匹配");

public:
    // spec_ 先立（发命令 / 取时限 / 造收集器）；wake_ = RunWake（收集器由 spec_.makeCollector 现造
    // + 派发 lambda [one-shot exchange h_ + 记结局/成品 + 恢复]）+ 表配置皆在 ctor 定死。派发 lambda
    // 捕 this、读 h_/status_/result_ 于调用期（彼时挂起已成、h_ 就位）；恢复即出栈其后不碰成员，不
    // 停表。（拒收/发败路 wake_ 白造一次——error 路可忽略。）
    RunAwaiter(DeviceT &dev, SpecT spec)
        : dev_(dev), spec_(std::move(spec)),
          wake_(std::make_shared<RunWakeT>(spec_.makeCollector(), [this](const WaitStatus s, const QByteArray f)
          {
              if (const auto once = std::exchange(h_, {})) { status_ = s; result_ = std::move(f); once.resume(); }
          }))
    {
        timer_.setSingleShot(true);
        // 到点小灶：弱持 wake_、投 Timeout（无成品帧 {}）。定时器不判存、Qt 连接自持随本类亡。
        timer_.callOnTimeout([w = std::weak_ptr(wake_)]
                             { if (const auto f = w.lock()) (*f)(WaitStatus::Timeout, {}); });
    }
    RunAwaiter(const RunAwaiter &) = delete;
    RunAwaiter &operator=(const RunAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    // 每次挂起四拍：① 记续体 h_；② 上桩（弱形递交 wake_ 给设备，鉴权在设备；败 = 拒收 [被占/
    // 未连]，弃桩不挂起——status_ 留 Rejected）；③ 发启动命令（buildStart 取自 spec_）——桩先就位、
    // 命令后发（响应头包零丢窗；发败即 return false 不挂起，等待器随全表达式析构 → wake_ 亡桩过期，
    // 零手工回滚——status_ 亦留 Rejected）；④ 登记取消（交令牌）+ 起表（timeoutMs 取自 spec_）。挂起
    // 成功后结局全由派发写（交付投 Ready / 表投 Timeout / 令牌投 Aborted）；没挂起成 = 留出生态 Rejected。
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        auto &p = h.promise();
        h_ = h;
        if (!dev_.start(wake_, p.lock_))    // 上桩鉴权在设备（p.lock_ = 锁令牌）：败 = 拒收（被占/未连）
            return false;                   // status_ 留 Rejected；桩未装、await_resume 不停机
        if (!dev_.send(spec_.buildStart())) // 发启动命令：发败 ≈ 设备没连接
            return false;                   // status_ 留 Rejected；桩随 wake_ 亡自动过期，零手工回滚
        // 打断小灶：弱持 wake_、投 Aborted（无成品帧 {}）——与到点小灶同构、唯结局异，交令牌 rearm。
        p.enterAwait([w = std::weak_ptr(wake_)]
                     { if (const auto f = w.lock()) (*f)(WaitStatus::Aborted, {}); });
        timer_.start(spec_.timeoutMs());    // 起表：到点 = (*wake_)(Timeout, {})
        return true;
    }

    // 撤除口径：仅 Aborted 下发停机（挂起中被打断 = 设备还在动，需喊停）——Ready 自然完成、Timeout
    // 待协程重来一轮、Rejected（没挂起成）本不是我们的锁段，三者皆不停机。buildStop 取自 spec_（只读
    // const 参数、与在飞 feed 并发安全）。表不必显式停（单发 + 派发 one-shot 门兜迟到，成员表随本类
    // 亡）。成品仅交付路经派发塞进 result_（非 Ready 路派发收 {}，本空）。
    [[nodiscard]] RunResult await_resume()
    {
        if (status_ == WaitStatus::Aborted)
            dev_.send(spec_.buildStop());
        return {status_, std::move(result_)};
    }

private:
    DeviceT &dev_;
    SpecT spec_;                                          // 采集参数类：buildStart/buildStop/timeoutMs + makeCollector
    std::shared_ptr<RunWakeT> wake_;                      // 运行态句柄 = 派发 + collector（设备弱桩观测；令牌/表弱持）
    QTimer timer_;                                        // [仅主] 超时表：成员即表，帧亡表亡（挂起期恒活）
    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽（派发 lambda 内 exchange 仲裁）
    WaitStatus status_ = WaitStatus::Rejected;            // 出生态 = 没挂起成（拒收）；挂起后派发写 Ready/Timeout/Aborted
    QByteArray result_;                                   // [仅主] 成品帧槽（交付路经派发塞入，await_resume 交出）
};
