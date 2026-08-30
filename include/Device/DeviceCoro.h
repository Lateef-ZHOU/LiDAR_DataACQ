#pragma once
#include <coroutine>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QByteArray>
#include <QTimer>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器三家。
// 把设备栈的寿命形状 API 翻译成 `co_await RunAwaiter{...}` 一行（单台或任意型号名单）；面向
// 调用方，对编排零认知——RUNManager 只是第一个消费者。
// 等待器只管**一次**等待、交结局枚举（Ready / Timeout / Aborted / Rejected）。run 的可靠性是
// Device 内政（看门狗换斗重发，超时不出协程）——协程循环只为多帧 / 业务节拍，不为重试。
//
// 三方分工（关键：谁触发 resume 的对象必须活得比 resume 久）：
//   · 等待器（co_await 临时量）——挂起骨架 / 结局记账；Sleep 自带表，Run 把表 / 重试 / 撤除
//     全托 Device。小灶 lambda 直捕 this / dev（弱观测退役）——安全系结构事实：单线程 + 每
//     await rearm 覆写 + destroy 前必先取消 ⇒ 令牌 / 表的促调只可能发生在"本等待器正挂起"
//     期间，this 恒活；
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
        // DeviceLock（持等待器现造的取消 lambda；调锁 = 打断当前挂起的等待）。[仅主]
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

        // 登记当前挂起等待的取消 lambda（等待器 await_suspend 现造：Sleep 直促醒、Run 停机促发
        // ——见各自类注）：**令牌换弹**——每 await 覆写。未持锁（lock_ 空）即不可打断——无锁
        // 本就无 drain 路径，如实静默。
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

// WaitStatus（一次等待的结局 Ready/Timeout/Aborted/Rejected）定义在 UniqueFn.h：Device 促发
// 回调要投结局，故住底座层，本文件经 include 链取用。协程照结局 break / continue / co_return。

// ── 等待器三家（TryLock / SleepAwaiter / RunAwaiter）各自独立、不共享基类。共同形状（约定）：
//    · await_ready 恒 false——完成通道唯一，"本就无等待"走 await_suspend 返 false 支；
//    · one-shot 门 = h_ exchange（唯一仲裁）：谁先 exchange 到续体谁恢复，后到打空静默；
//    · 到点路必存在、挂起不永眠：Sleep 成员表；Run 靠 Device 看门狗（周期重试，不促醒）+
//      三出口（交付 / 用户停 / 断联级联），不冻结；
//    · 结局编码：出生态 = 没成（Sleep status_ = Aborted 兜底不可达；Run 账本全单 Rejected 拒收
//      即此），恢复路写终值；
//    · 促调即出栈：exchange + resume 之后不得再碰任何成员（协程可能同步把等待器一并带走）；
//    · 小灶直捕 this / dev（弱观测退役）：单线程 + 每 await rearm 覆写 + destroy 前必先取消
//      ⇒ 促调只可能发生在本等待器正挂起期间，this 恒活；Device 侧迟到投递由交换门静默作废；
//    · 拷贝 / 赋值 delete（co_await 全表达式临时量，不可搬运）。
// 两家真身已薄（Sleep = 表 + 两小灶；Run = 递交 + 搬运），共同肉所剩无几——抽基类悬案降级。

// ============================================================
// Resumer — 促发出栈化：续体只在本对象**析构**时恢复。
// 促发即出栈（resume 可能同步跑完协程、连等待器本体一并带走），故"促发之后不得再碰任何成员"
// 是这批小灶的共同铁律——而铁律靠纪律守就是脆的：后人往块尾添一行就是 UAF，且编译器不吭声。
// 本件把它换成**形式属性**：促发登记（arm）与促发本身（~Resumer）分离，局部量析构必晚于块内
// 全部语句 ⇒ 无论后人在块里加什么，都天然早于促发；要写出"促发后碰 this"得先绕过本类。
// 用法：块首立一个，条件满足时 arm 交出续体，其余照写——促发点不再出现在任何 this 语境里。
// 态①：两扇赋值门 delete + 拷贝/移动构造 delete（促发权独一份，搬运即双促发），只手写析构。
// ============================================================
class Resumer final
{
public:
    Resumer() = default;
    Resumer(const Resumer &) = delete;
    Resumer(Resumer &&) = delete;
    Resumer &operator=(const Resumer &) = delete;
    Resumer &operator=(Resumer &&) = delete;

    // 空槽 = 不促发（未 arm / 交换门打空）；促发在此，且此后本作用域已无代码可执行。
    ~Resumer()
    {
        if (h_)
            h_.resume();
    }

    // 登记待促发的续体（交换门的产物，可能为空——空即不促发）。
    void arm(const std::coroutine_handle<DeviceCoro::promise_type> h) noexcept { h_ = h; }

private:
    std::coroutine_handle<DeviceCoro::promise_type> h_{};
};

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
// 两支小灶 lambda 直捕 this、共用 h_ exchange 一门——**到点**投 Timeout（交 QTimer）、**打断**
// 投 Aborted（交令牌 rearm），同构唯结局异；谁先 exchange 到续体谁恢复，后到打空静默。
// 直捕安全：表小灶随成员表亡（Qt 连接同灭，绝无迟到 fire）；令牌小灶的促调只可能发生在本等待
// 器正挂起期间（文件头分工注）——弱观测哨兵就此退役。
// 睡满 = Timeout（本等待器的"成功"就是超时）；被打断 = Aborted；Ready / Rejected 结构不可达
// （无人交付、恒挂起成）。ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点 = 让一轮）。
// ============================================================
class SleepAwaiter final
{
public:
    // 表配置在 ctor 定死；恢复即出栈，其后不碰成员、不停表——resume 同步把本类连表一并析构。
    explicit SleepAwaiter(const int ms) : ms_(ms)
    {
        timer_.setSingleShot(true);
        timer_.callOnTimeout([this]
                             {
                                 Resumer resume; // 促发出栈化（见 Resumer 类注）
                                 if (const auto once = std::exchange(h_, {}))
                                 {
                                     status_ = WaitStatus::Timeout;
                                     resume.arm(once);
                                 }
                             });
    }
    SleepAwaiter(const SleepAwaiter &) = delete;
    SleepAwaiter &operator=(const SleepAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        h_ = h;
        // 打断小灶：与到点小灶同构、唯结局异，交令牌 rearm。
        h.promise().enterAwait([this]
                               {
                                   Resumer resume; // 促发出栈化（见 Resumer 类注）
                                   if (const auto once = std::exchange(h_, {}))
                                   {
                                       status_ = WaitStatus::Aborted;
                                       resume.arm(once);
                                   }
                               });
        timer_.start(ms_ > 0 ? ms_ : 0); // 起表
        return true;
    }

    [[nodiscard]] WaitStatus await_resume() const noexcept { return status_; } // 结局由小灶记好

private:
    const int ms_;
    QTimer timer_;                                        // [仅主] 成员即表：帧亡表亡（挂起期恒活）
    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽（两小灶 exchange 仲裁）
    WaitStatus status_ = WaitStatus::Aborted;             // 出生态 = 没等成（恒挂起成，实际必被小灶改写）
};

// RunAwaiter 的单台结果 = 结局 + 成品（名单结果 = 与递交同序的 vector）。
struct RunResult
{
    WaitStatus status;
    QByteArray frame; // 仅 Ready 有料（Aborted / Rejected 收 {}；Timeout 对 run 不可达——内政化）
};

// 聚合谓词：全员交付才算齐（协程按此 break / co_return；空名单空账 = vacuous true）。
[[nodiscard]] inline bool allReady(const std::vector<RunResult> &results)
{
    for (const RunResult &r : results)
        if (r.status != WaitStatus::Ready)
            return false;
    return true;
}

// ============================================================
// RunItem — 一单采集的**绑定件**（调用点拼写 `{dev, spec}`）：一台设备 + 一份规格，装订成一支
// 启动闭包。设备具体型在此就地擦除——"任意型号的名单"是持有点无法具名具体型的地方，正是擦除
// 的合法居所（无名闭包）；等待器遂能以运行期名单驱动任意型号、任意数量的组合。
// 只管"怎么启动一台 + 这一单怎么收场"：启动成功即交还 DeviceBase*（收尾只认锁层虚口 stop，
// 无须再擦一次型），由等待器据此落座 RunGuard；拒收还 nullptr。撤单不在本件——归 RunGuard 的
// 析构；**结果记在本件自己账上**（出生态 Rejected = 没成），等待器遂不必再持平行账本。
// ============================================================
class RunItem final
{
public:
    // 装订：规格 move 入闭包暂存；完成回调此刻未知（等待器递交时现造），故延迟到 start 才合铸
    // RunState 交割 Device。
    template <typename DeviceT>
    RunItem(DeviceT &dev, typename DeviceT::SpecType spec)
        : start_([&dev, spec = std::move(spec)](DoneFn done, const std::weak_ptr<DeviceLock> &lock) mutable
                 { return dev.start(RunState(std::move(spec), std::move(done)), lock) ? &dev : nullptr; })
    {
    }

    // 递交（一次性：规格 move 交割——等待器恰调一次）。返回值双职：非空 = 收下了，且这就是
    // 该落座 RunGuard 的那台设备（具体型就此擦净）；nullptr = 拒收。
    [[nodiscard]] DeviceBase *start(DoneFn done, const std::weak_ptr<DeviceLock> &lock)
    {
        return start_(std::move(done), lock);
    }

    // 结账 [主]：本单账记在本单身上（等待器捕本件引用直调——**不认下标**，遂无平行账本）。
    void settle(const WaitStatus s, QByteArray f) { result_ = {s, std::move(f)}; }

    [[nodiscard]] const RunResult &result() const noexcept { return result_; }

private:
    std::function<DeviceBase *(DoneFn, const std::weak_ptr<DeviceLock> &)> start_;
    RunResult result_{WaitStatus::Rejected, {}}; // [仅主] 本单账：出生态 = 压根没挂起成
};

// ============================================================
// RunGuard — 已启动的一单（**在跑件**）：构造即在跑、**析构即撤单**。收尾零类型擦除——stop 是
// DeviceBase 虚口（签名不吃 SpecT），故只需认一个 DeviceBase&。
// 撤单幂等是本件成立的支点：已交付（Device 早已摘空 run_，无词可发）/ 已撤过 / 锁已易主，
// stop 皆 no-op——故"析构即撤单"对三条出路（交付 / 取消 / 拒收回滚）一视同仁，**无须在析构里
// 分辨死法**，也无须任何"已启动"标志位。
// 两态封门取态①：引用 + const 成员自动焊死两扇赋值门，拷贝 / 移动构造显式 delete，只手写析构
// （撤除独居）。不可搬运零代价——名单定长一次建好、永不扩容 ⇒ 元素永不搬运。
// ============================================================
class RunGuard final
{
public:
    RunGuard(DeviceBase &dev, std::weak_ptr<DeviceLock> lock) noexcept
        : dev_(dev), lock_(std::move(lock)) {}
    RunGuard(const RunGuard &) = delete;
    RunGuard(RunGuard &&) = delete;

    ~RunGuard() { dev_.stop(lock_); } // 撤单：验锁 + 各拍幂等（见 Device::stop）

private:
    DeviceBase &dev_;                        // 引用成员：自动焊死两扇赋值门
    const std::weak_ptr<DeviceLock> lock_;   // 弱持令牌（强持即自持环）
};

// ============================================================
// RunAwaiter — "一批 run"的协程面（名单进、结果单出）：任意型号、任意数量，单台即一单名单
// （糖构造保留旧拼写）。真身仍全在各 Device（start 安置状态 / 看门狗换斗重试 / stop 撤除促
// 发），本类只做**分发与合账**：
//   · 递交：逐单 start，**全有全无**——成功者当场落座 RunGuard（构造即在跑）；任一拒收即
//     **局部名单出作用域自动撤单**（其同步促发 Aborted 只记账：h_ 未设，绝无未挂起 resume），
//     不挂起、余单留出生态 Rejected；
//   · 合账：单单一支完成回调 [主] 结账 + 销账，**末单促发**（pending 归零 → exchange 续体）
//     ——交付与打断同门合账，谁先到记谁。**账随单走**：回调捕本单引用直调 settle，结果记在
//     RunItem 自己身上，平行账本与下标捕获双双消亡；促发经 Resumer 出栈化（见其类注）；
//   · 取消：令牌一支小灶**移出即死**（`std::move(running_)` 到栈局部，析构逐个撤单）——末单
//     在飞 stop 同步促发即 resume、可能连等待器本体一并带走，而局部名单在栈上不受影响；已结单
//     的 stop 是幂等 no-op，绝无亡后促发；执行中的本小灶由 DeviceLock"拷局部再调"护住令牌自杀。
//   const auto rs = co_await RunAwaiter(dev, XxxSpec{...});            // 单台
//   const auto rs = co_await RunAwaiter({{daq1, s1}, {gmb, s2}});      // 混编名单（结果与名单同序）
//   if (!allReady(rs)) co_return false;
// 锁：协程唯一令牌通用全名单（TryLock 本就把全员锁在同一令牌名下——一帧一令牌）；完成回调
// 直捕 this 的安全仍系"destroy 前必先取消"机制事实（挂起中等待器恒活，促发即摘槽）。
// TODO(官邸 Spec 族落地)：调用点现造具体 XxxSpec；本类已就位。
// ============================================================
class RunAwaiter final
{
public:
    explicit RunAwaiter(std::vector<RunItem> items) : items_(std::move(items)) {}

    // 单台糖：旧拼写 RunAwaiter(dev, XxxSpec{...}) 原样可用（一单名单）。
    template <typename DeviceT>
    RunAwaiter(DeviceT &dev, typename DeviceT::SpecType spec)
        : RunAwaiter(std::vector<RunItem>{RunItem(dev, std::move(spec))}) {}

    RunAwaiter(const RunAwaiter &) = delete;
    RunAwaiter &operator=(const RunAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    // ① 逐单递交（h_ 此刻未设：撤单路的同步促发 exchange 到空手、只记账不 resume——"促发打进
    // 未挂起续体"结构性不可达）；② 全员就位才续命 + 记续体 + 登记取消（此后至挂起完成无促发路：
    // 交付全走队列，取消无事件可插）。无单可等则不挂起（空名单 / 空账即果）。
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        auto &p = h.promise();
        // 在跑名单**定长一次建好**：N 个空位，此后只就地落座、永不扩容 ⇒ 元素永不搬运
        // （RunGuard 遂可彻底不可搬运）。局部持有 = 全有全无的执行者：中途拒收即出作用域，
        // 已落座者随之逐个析构撤单，无手写回滚循环、无下标体操。
        std::vector<std::optional<RunGuard>> running(items_.size());
        for (std::size_t i = 0; i < items_.size(); ++i) // ① 逐单递交
        {
            RunItem &item = items_[i];
            DeviceBase *const dev = item.start(makeDone(item), p.lock_);
            if (!dev)         // 拒收：局部名单析构 = 撤已启动者
                return false; // 不挂起：撤单已记 Aborted，失败单与余单留 Rejected
            running[i].emplace(*dev, p.lock_); // 落座：构造即在跑
            ++pending_;
        }
        if (pending_ == 0) // 无单可等（空名单）：空账即果
            return false;
        running_ = std::move(running); // ② 续命：全员就位才移入成员（vector 移动偷缓冲，元素不动）
        h_ = h;                        //    续体后置（见函数注）
        // 取消小灶：移出即死——名单移到栈局部，其析构逐个撤单。末单 stop 同步促发即 resume、
        // 可能连本等待器一并带走，而局部名单在栈上不受影响。令牌不必捕（各单自持弱令牌）。
        p.enterAwait([this] { const auto dying = std::move(running_); });
        return true;
    }

    // 汇总各单自记的结果（递交序 = 结果序）。恢复路必经此口，各单账此刻皆已定。
    [[nodiscard]] std::vector<RunResult> await_resume() const
    {
        std::vector<RunResult> results;
        results.reserve(items_.size());
        for (const RunItem &it : items_)
            results.push_back(it.result());
        return results;
    }

private:
    // 单单一支完成回调：结账 + 销账，末单促发。**捕本单引用而非下标**——账随单走，等待器遂无
    // 平行账本（items_ 建成后不再增删，引用恒稳）。回调全在 [主] 促发（Device 交付 / 停止皆主
    // 线程），计数免原子；促发经 Resumer 出栈化，本体内一切访问结构性早于 resume。
    DoneFn makeDone(RunItem &item)
    {
        return [this, &item](const WaitStatus s, QByteArray f)
        {
            Resumer resume; // 促发出栈化：下方一切早于它（见 Resumer 类注）
            item.settle(s, std::move(f));
            if (--pending_ == 0)
                resume.arm(std::exchange(h_, {})); // 交换门仲裁：打空即不促发
        };
    }

    std::vector<RunItem> items_;                          // 名单：一单 = 下单方式 + 本单账（全程存活）
    std::vector<std::optional<RunGuard>> running_;        // [仅主] 在跑名单：空 = 未武装；亡即撤单
    int pending_ = 0;                                     // [仅主] 在飞计数：末单归零促发
    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽（exchange 仲裁）
};
