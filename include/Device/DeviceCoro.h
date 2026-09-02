#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <optional>
#include <tuple>
#include <optional>
#include <utility>
#include <vector>
#include <QTimer>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器三家。
// 把设备栈的寿命形状 API 翻译成 `co_await RunAwaiter{...}` 一行（单台或任意型号名单）；面向
// 调用方，对编排零认知——RUNManager 只是第一个消费者。
// 等待器只管**一次**等待，交出的果一律"出生态即没成"：TryLock / Sleep 交 bool，Run 交回收齐的
// 斗（空份额 = 没成）。run 的可靠性是 Device 内政（看门狗换斗重发，超时不出协程）——协程循环
// 只为多帧 / 业务节拍，不为重试。
//
// 四方分工（关键：谁触发 resume 的对象必须活得比 resume 久）：
//   · 等待器（co_await 临时量）——写一个 onSuspend 钩子即成；Sleep 自带表，Run 把表 / 重试 /
//     撤除全托 Device，撤单归自己的析构；
//   · 组合（AwaiterBase::Cell，shared 私有子对象）——只装"必须活过等待器"的两样：采集数据与
//     续体。交出去的一律是弱观测的可调物：等待器亡即组合亡、promote 打空，**寿命安全是形式
//     属性**，不靠"促调只发生在挂起期间"的论证；
//   · promise——持锁令牌 lock_（身份 + 取消入口）与取消槽 cancel_（每次挂起前写入的那支铃），
//     锁务收归自身；
//   · DeviceCoro——纯协程寿命持有者（eager 启动 + 析构唯一拆帧 + done）。
// ============================================================
class DeviceCoro
{
public:
    struct promise_type
    {
        // 变量取消槽：**每次挂起前由等待器写入槽里的铃**（换弹处只此一个——令牌那边是常量份额）。
        // 独立寿命的小格而非帧内成员：令牌与本协程各持一份，令牌遂**不必碰帧**，悬空结构性不成立
        // （详见 DeviceLock 类注）。份额终身不换手（const），换的是里面那支铃：
        //   · 唯一写者 = AwaiterBase::await_suspend（挂起成立之后才写，写的是"唤醒本次等待"）；
        //   · 空 = 当前无等待可打断；清理与 lock_ 同在 final_suspend。[仅主]
        const std::shared_ptr<std::function<void()>> cancel_ = std::make_shared<std::function<void()>>();

        // 锁令牌：**出生即备**（身份 + 上面那支取消槽的一份常量份额），收尾即自杀。
        //   · 身份：控制块即 identity——设备 lockMatches 比对、weak 观测的就是它；
        //   · 取消入口：调它 = 读槽 = 打断当前挂起的那次等待；
        //   · 唯一 reset 点 = final_suspend（"放锁 = 令牌自杀"：全设备 weak 同刻过期即空闲，
        //     done 帧滞留不占设备）。
        // 出生即备而非试锁时才造：**试锁遂不必碰 promise**，TryLock 拿钩子给的弱形去发牌即可
        // （见其类注）；副作用是裸跑协程（从不试锁）也有令牌，于是 ~DeviceCoro 也能体面打断
        // 它的等待——从前那种"无令牌 ⇒ 直接拆帧"的粗暴路径随之消失。[仅主]
        std::shared_ptr<DeviceLock> lock_ = std::make_shared<DeviceLock>(cancel_);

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
            lock_.reset();    // 令牌自杀：放锁与取消入口同灭（全设备 weak 过期即空闲）
            *cancel_ = nullptr; // 槽内清空（对称收尾；此后即便有人持令牌也调不到东西）
            return {};
        }
        void return_value(bool) noexcept {}    // 锁的释放不在此——final_suspend 全路径覆盖
        void unhandled_exception() noexcept {} // 协程体不抛；兜底吞掉（出口仍经 final_suspend）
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
            if (const auto lock = h_.promise().lock_) // 空 = 已收尾（令牌出生即备，故未收尾必非空）
                (*lock)(); // ① 优雅退出（收掉当前挂起的等待）
        h_.destroy();      // ② 释放帧
    }

    // 帧已结束（co_return 后停在 final_suspend）。"槽空闲"的另一半（判空）归包装持有者。
    [[nodiscard]] bool done() const { return h_.done(); }

private:
    const std::coroutine_handle<promise_type> h_; // 构造即持活帧，终身不换手
};

// ── 等待器三家（TryLock / SleepAwaiter / RunAwaiter）**同出一门**（AwaiterBase），各写一个
//    onSuspend 钩子即成。共同形状（约定）：
//    · await_ready 恒 false——完成通道唯一，"本就无等待"走 await_suspend 返 false 支；
//    · one-shot 门 = 组合里的续体槽（exchange 仲裁）：谁先夺到谁恢复，后到打空静默；
//    · 到点路必存在、挂起不永眠：Sleep 成员表；Run 靠 Device 看门狗（周期重试，不促醒）+
//      三出口（交付 / 用户停 / 断联级联），不冻结；
//    · 结局编码：出生态 = 没成（TryLock / Sleep 出生 false；Run 全单空份额——拒收即此），恢复
//      路写终值；被打断时交的正是组合里当下那份；
//    · 交出去的可调物只弱观测组合（不认等待器）：promote 成即证组合活、promote 空即静默作废；
//      促发后组合由该强份额续命，故"resume 之后碰它"不再是 UAF；Device 侧迟到投递另有交换门；
//    · 拷贝 / 赋值 delete（co_await 全表达式临时量，不可搬运；const 强份额成员自动焊死赋值门）。
// **只写钩子**：挂起定式（持组合 + co_await 三口 + 置续体时机 + 登记取消铃）全收进 AwaiterBase
// ——新增一种等待 = 写一个类、一个 onSuspend。四十五裁"等待器继承体系全删、待重抽基类"的后半
// 句至此兑现，三家无一例外：连"从不挂起"的 TryLock 也同门，因为**不挂起本就是钩子返 false 的
// 正常分支**，且它交的果照样经组合上行（见其类注）。

// ============================================================
// AwaiterBase<DataT> — **等待器唯一的基类**（契约面向派生方）：把"安全提交 + 安全恢复"
// 一次做对，派生类只写一个钩子。
// 解的是长期两难：
//   ① 恢复协程绝不能依赖等待器活着——resume 同步跑协程，可能连等待器一并带走（踩踏）；
//   ② 又不能与等待器全然脱钩——续体是哪个等待器交出来的，就得在"它仍在挂起"的语境里促发。
// 解法 = **组合**（Cell：必须活过等待器的两样东西 = 采集数据 + 续体），由本类 make_shared 建、
// 以唯一强份额持有；交到外界的一律是 Resumer——**只弱观测组合**：
//   · 等待器一死，强份额随之亡 ⇒ 迟到的 Resumer promote 到空、直接返回：**碰不到死等待器，更
//     不可能误促发**（②由 promote 成败如实回答，不再靠"促调只发生在挂起期间"那类结构论证）；
//   · promote 到的强份额持过整调 ⇒ 促发之后组合仍在，"resume 后不得碰任何成员"的铁律降格为
//     "碰到的一定是活对象"（①）。
// 组合是**私有嵌套类型**：外人无从名之、无从建之，"必须被 shared 拥有"遂无从违反（不必另设钥
// 匙门，也不必 enable_shared_from_this——弱份额由本类现取）。
// **arm 的时机**：钩子先跑（递交 / 起表 / 登记回调），**返回 true 才置续体**。顺序不可颠倒——
// Run 的递交若中途拒收会就地撤单并同步交数据，此刻门若已开就会 resume 一个尚未挂起的协程（UB）；
// 派生类不参与这个顺序，也就写不错。此期间 Resumer 照常**收下数据**（await_resume 紧接着就取，
// 不挂起路径的结果因此照样如实），只是门空、不促发。
// ============================================================
template <typename DataT>
class AwaiterBase
{
    // 组合：只装"回调最终要提交的东西"与续体。派生类的在飞账本 / 表 / 参数都不在这里——各自
    // 按需自理（见 RunAwaiter 的账本：它自持强份额、诸铃只弱观测）。
    struct Cell
    {
        explicit Cell(DataT d) : data(std::move(d)) {}
        DataT data;
        std::coroutine_handle<DeviceCoro::promise_type> h{}; // one-shot 续体槽（全栈唯一住所）
    };

public:
    // ── Resumer：交给外界的唯一形态——**就是一支 lambda**（擦除成 std::function，不另立类型）。
    //    语义极简：**观测还在就提交数据并恢复协程**，观测没了就返回。它不问"该不该恢复"：那是
    //    调用方的事（多任务等待器自封拉铃攒账，攒齐了才打包调它一次；见 RunAwaiter）。
    //    擦除是刻意的：下游模块（设备的完成回调、令牌的取消回调、表的到点回调）**不必认识等待
    //    器、也不必认识本类**——收一个 std::function<void(DataT)> 就够，组合的类型全程不外露。
    using Resumer = std::function<void(DataT)>;

    AwaiterBase(const AwaiterBase &) = delete;

    // 完成通道唯一："本就无等待"走 await_suspend 返 false 支，不设 ready 捷径。
    bool await_ready() const noexcept { return false; }

    bool await_suspend(const std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        auto &p = h.promise();

        // 现造一支 Resumer：只弱观测组合——提交在前、促发在后，交换门保证一次性。
        // "尚未挂起"（递交期回滚）时门本就是空的：此时数据照收，只是无人可促。
        const Resumer resume = [cell = std::weak_ptr(cell_)](DataT data)
        {
            const auto alive = cell.lock();
            if (!alive)
                return; // 等待器已亡：迟到促调静默作废
            alive->data = std::move(data);                    // 提交在前
            if (const auto once = std::exchange(alive->h, {})) // 交换门：一次性，后到打空静默
                once.resume();                                // 促发在后；其后不碰任何成员
        };
        // 钩子只拿两样：Resumer 与令牌的**弱形**（只作身份：下单 / 撤单用，既调不动也改不了）。
        // promise 不外递；取消槽亦不外递——登记是基类的事，见下。
        if (!onSuspend(resume, p.lock_))
            return false; // 不挂起（拒收 / 空名单）：门未开、槽已空，钩子里的同步提交只落数据

        cell_->h = h; // 置续体：派生类的钩子签名里没有 coroutine_handle，遂无从外泄
        // **挂起成立之后**才登记取消铃，而铃的全部内容就是**唤醒**：数据不必交（组合里存的就是
        // 当下那份——出生态即"没成"），收尾也不必管——**谁发出去的东西谁在自己析构里收**（见
        // ~RunAwaiter：协程一恢复就走出 co_await 全表达式，而临时量的析构必早于下一条语句，
        // 故设备停机必先于协程的下一步）。铃自足：只捕组合的弱份额，不碰等待器、不碰协程帧。
        // 开门那几行与上面 Resumer 同形——两处促发点相邻可对照，不再抽原语。
        *p.cancel_ = [cell = std::weak_ptr(cell_)]
        {
            const auto alive = cell.lock();
            if (!alive)
                return; // 等待器已亡：迟到促调静默作废
            if (const auto once = std::exchange(alive->h, {})) // 交换门（打空即已有人恢复过）
                once.resume();
        };
        return true;
    }

    // 出生态即"没成"的那份数据（派生类在 ctor 里定），故不挂起路径与被打断路径都如实有果。
    // 取出 → 清门 → 交出，与 Resumer 对称：**两条出路都把门关上**。
    //   · 取出用 move：组合随本器即亡，没必要给 RunResults 里那 N 个份额各做一次原子递增；
    //     此后落到组合上的迟到写入（写进 moved-from 的数据）无害，且下一拍随组合一起亡。
    //   · 清门是**保险不是补漏**：促发路已由 Resumer 的 exchange 关过、不挂起路压根没开过门
    //     ——今日不可达。留它是为了将来谁在"开门"与"挂起"之间插进新路径时仍有兜底。
    [[nodiscard]] DataT await_resume() const
    {
        DataT out = std::move(cell_->data);
        cell_->h = {};
        return out;
    }

protected:
    explicit AwaiterBase(DataT data) : cell_(std::make_shared<Cell>(std::move(data))) {}
    ~AwaiterBase() = default; // 从不经基类销毁（等待器恒以具体型析构）——非虚 + protected 封死裸删门

private:
    // 挂起钩子（**私有纯虚**，NVI：可变点全私有虚，公开面只 co_await 三口）。给 Resumer 与令牌
    // ——钩子要的只有这两样，故不递 promise（那会把 lock_ / final_suspend / 帧本身一并交出去，
    // 最小权限不成立）。返 false = 不挂起。
    // 挂起钩子（NVI 可变点）：递交 / 起表 / 挂自家的铃；返 false = 不挂起。
    virtual bool onSuspend(const Resumer &resume, const std::weak_ptr<DeviceLock> &lock) = 0;


    const std::shared_ptr<Cell> cell_; // 唯一强份额：本器一死组合即亡，外挂诸铃的 weak 当场过期
};

// ============================================================
// TryLock — 递交设备名单、逐台试锁。协程体首行：
//   `if (!co_await TryLock{ptz_, daq_}) co_return false;`
// 与两位同门同形（继承 AwaiterBase<bool>，只写一个 onSuspend）：试锁是**同步动作**，钩子当场
// 把成败经 Resumer 交进组合、返 false 不挂起，await_resume 紧接着取果——"不挂起路径的结果照样
// 如实"正是基类的既定形制，本器是它最纯粹的用例（全程无续体、无取消铃）。
// 令牌不由本器创建：协程出生即备（promise::lock_），钩子拿到的弱形就是那枚身份牌，试锁 = 把它
// 发给各设备。故本器**不必碰 promise**，与最小权限一致。
// 名单收 vector 而非变参：本器是具体非模板类，构造期即把设备族收成 DeviceBase& 名单持有
// （reference_wrapper：读作引用、底下是指针，声明与调用点皆无裸 *）。
// 败了自觉退出：已锁部分随协程收尾自动结清（co_return → final_suspend → 令牌自杀 → 全设备
// weak 同刻过期）。按用法约定失败即 co_return，那一步就在下一条语句，故与"当场归还"无异。
// 成了锁段 = 剩余整条协程，无手动释放口。
// ============================================================
class TryLock final : public AwaiterBase<bool>
{
public:
    template <typename... Devs>
    explicit TryLock(Devs &...devs) : AwaiterBase(false), devs_{devs...} {} // 出生态 = 没锁上

private:
    // 挂起钩子（基类 NVI 调用）：逐台发牌，全员成功才交 true；恒返 false 不挂起。
    bool onSuspend(const Resumer &resume, const std::weak_ptr<DeviceLock> &lock) override
    {
        for (DeviceBase &d : devs_)
            if (!d.tryLock(lock))
                return false; // 半途失败：出生态即 false，无须提交
        resume(true);
        return false;
    }

    const std::vector<std::reference_wrapper<DeviceBase>> devs_;
};

// ============================================================
// SleepAwaiter — 协程定时等待（可打断）：单发 QTimer 成员即表（器亡表亡，绝无迟到 fire）。
// 采集数据 = 一枚 bool（**睡满了没有**），无账可攒：到点铃只是"调一次 Resumer"交 true；
// **取消路一行不写**——出生态就是 false，被打断时基类直接开门恢复，协程读到的自然是"没睡满"。
// 两条路谁先夺到门谁恢复；二值即全集（无人交付、恒挂起成），故不设枚举——与 TryLock 同调：
// **co_await 一个等待器得到的 falsy 就是"没成"**（原 WaitStatus 四值一路收敛，至此整族消亡）。
// ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点 = 让一轮）。
// 后到的那支铃仍会写一次结局，但那发生在协程已恢复之后（await_resume 在 resume 内同步取完值），
// 观察不到——故不为它另设仲裁位。
// ============================================================
// SleepAwaiter — 协程定时等待（可打断）：单发 QTimer 成员即表（器亡表亡，绝无迟到 fire）。
// 采集数据 = 一枚 bool（**睡满了没有**），无账可攒：到点铃只是"调一次 Resumer"交 true；
// **取消路一行不写**——出生态就是 false，被打断时基类直接开门恢复，协程读到的自然是"没睡满"。
// 两条路谁先夺到门谁恢复；二值即全集（无人交付、恒挂起成），故不设枚举——与 TryLock 同调：
// **co_await 一个等待器得到的 falsy 就是"没成"**（原 WaitStatus 四值一路收敛，至此整族消亡）。
// ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点 = 让一轮）。
// 后到的那支铃仍会写一次结局，但那发生在协程已恢复之后（await_resume 在 resume 内同步取完值），
// 观察不到——故不为它另设仲裁位。
// ============================================================
class SleepAwaiter final : public AwaiterBase<bool>
{
public:
    explicit SleepAwaiter(const int ms) : AwaiterBase(false), ms_(ms) // 出生态 = 没睡满（被打断）
    {
        timer_.setSingleShot(true);
    }

private:
    bool onSuspend(const Resumer &resume, const std::weak_ptr<DeviceLock> &) override
    {
        // 只挂到点铃；**取消路一行不写**——出生态就是 false，基类被打断时直接开门恢复即正解。
        // 铃身即"调一次 Resumer"，且**必须是定元数的可调物**：泛型可调物（如 [resume](auto &&...)）
        // 在 Qt 眼里"元数不可推导"，connect 会把信号的全部实参塞进来——QTimer::timeout 是 private
        // signal，尾巴上还挂着 QPrivateSignal 标签，铃遂会被以 2 个参数调用。
        timer_.callOnTimeout([resume] { resume(true); }); // 到点铃：睡满了
        timer_.start(ms_ > 0 ? ms_ : 0);                  // 起表
        return true;
    }

    const int ms_;
    QTimer timer_; // [仅主] 成员即表：器亡表亡（挂起期恒活）
};

// ── RunResults：一批 run 的结果（**继承名单**，同 GimbalModel 之于关节表的先例）。下单序 =
// 结果序；**份额非空 ⟺ 这一单成了**，判成败的谓词遂是本类自己的事，不另立孤立函数。
// 结局即载荷：空 = 没成——拒收 / 打断 / 断联三路同形，无消费者需要区分（拒收的诊断在 onSuspend
// 当场最准，还知道是哪台）。出生态即全空，恰是既定的"出生态 = 没成"，无须另设枚举表达。
// 载荷是收集器份额而非字节成品：成品形制是型号知识（帧型攒 QByteArray、到位型攒实测角），压进
// 统一的"字节成品"是有损硬凑——故本层只搬份额、不认成品类型（见 UniqueFn.h Collector）。
// 取材归使用端（代客解引用禁令：判空 / 下行转型 / 读口全在这一端）：
//   if (const auto c = std::dynamic_pointer_cast<const HfnlCollector>(rs[0])) ... c->frame();
// 转型失败返空 = 结构性可查（Collector 因 feed 虚而是多态类型，dynamic_cast 可用；冷路一次）。
class RunResults : public std::vector<std::shared_ptr<const Collector>>
{
public:
    using vector::vector; // 继承构造（RunAwaiter 按名单长度建出生态：全空）

    // 全员交付才算齐（协程按此 break / co_return；空名单空账 = vacuous true）。
    [[nodiscard]] bool allReady() const
    {
        for (const auto &c : *this)
            if (!c)
                return false;
        return true;
    }
};

// ============================================================
// RunAwaiter — "一批 run"的协程面（名单进、结果单出）：任意型号、任意数量，单台即一单名单。
// 真身全在 Device（start 安置状态 / 看门狗换斗重试 / stop 撤除促发），本器只做分发与合账：
//   · 递交：逐单 start，**全有全无**——收下即落座在跑态；任一拒收即当场撤已启动者（未启动者
//     revoke 天然 no-op，故整表一扫，无部分区间、无逆序下标），返 false 不挂起；
//   · 合账：每单一支**自封的拉铃**（不是 Resumer）——结账 + 销账，**末单归零才打包 + 调 Resumer**。
//     促发权因此从不下发给设备：铃只会记账，恢复协程这件事只发生在打包那一刻；
//   · 取消：铃只管唤醒，**撤单归本器的析构**（协程一恢复就走出 co_await 全表达式，临时量析构
//     必早于下一条语句 ⇒ 设备停机必先于协程的下一步）。撤单期中途促发无碍：账本由铃强持，循环
//     不受等待器生死影响；已结之单的 revoke 恒 no-op（结账即销单），循环后半程碰不到任何活 run。
//   const auto rs = co_await RunAwaiter(dev, XxxSpec{...});            // 单台
//   const auto rs = co_await RunAwaiter({{daq1, s1}, {gmb, s2}});      // 混编名单（结果与名单同序）
//   if (!rs.allReady()) co_return false;
// 出生态 = N 个空份额（全没成）：一单未启动的拒收路径不挂起、直接取果，结果照样是 N 个"没成"，
// 绝不会退化成"空名单 vacuous 成功"。
// 锁：协程唯一令牌通用全名单（TryLock 本就把全员锁在同一令牌名下——一帧一令牌），弱持不成环。
// TODO(官邸 Spec 族落地)：调用点现造具体 XxxSpec；本器已就位。
// ============================================================
class RunAwaiter final : public AwaiterBase<RunResults>
{
public:
    // 实参**成对**：(设备, 规格) × N，单台就是 N=1 的退化——名单与单台遂共用一个 ctor，无糖可分。
    //   co_await RunAwaiter(daq1, s1);              // 单台
    //   co_await RunAwaiter(daq1, s1, gmb, s2);     // 混编名单（结果与下单同序）
    // 槽在**构造期**就建好：那一刻型号还在手上（挂起期就没了），故装订必须在此；就地 emplace，
    // 元素永不搬运，RunItem 遂可四门全焊。
    template <typename... Args>
        requires(sizeof...(Args) >= 2 && sizeof...(Args) % 2 == 0)
    explicit RunAwaiter(Args &&...args)
        : AwaiterBase(RunResults(sizeof...(Args) / 2)), // 出生态：N 个空份额 = 全没成
          slots_(sizeof...(Args) / 2)
    {
        auto pack = std::forward_as_tuple(std::forward<Args>(args)...);
        [&]<std::size_t... I>(std::index_sequence<I...>)
        {
            (slots_[I].emplace(std::get<2 * I>(pack), std::move(std::get<2 * I + 1>(pack))), ...);
        }(std::make_index_sequence<sizeof...(Args) / 2>{});
    }

    // 析构：**先脱钩再拆机**。成员逆序析构随即把槽逐个销毁 → 各单撤单停机 → 设备同步回铃，
    // 而那时槽正在析构、收集读不得——脱钩令诸铃只静默返回。协程此刻早已恢复（本器是 co_await
    // 全表达式的临时量，析构必在恢复之后），故不促发也不丢结果。
    ~RunAwaiter() { detached_ = true; }

private:
    // 挂起钩子（基类 NVI 调用）：逐单启动，**全有全无**。返 false = 拒收 / 空名单，不挂起；
    // 已启动者随本器析构由各单自撤（见 RunItem），无须手写回滚。
    bool onSuspend(const Resumer &resume, const std::weak_ptr<DeviceLock> &lock) override
    {
        for (std::optional<RunItem> &slot : slots_)
        {
            // 本单的拉铃：**设备交付 → 本单自己保存 → 提醒本器**；齐了才由本器收集 + 恢复。
            // 捕 this 安全系一条结构事实：本器析构时会逐单撤单，撤单即释放设备手里的这支铃
            // ——故**没有任何铃能活过本器**；析构期间射出的那些由 detached_ 挡下。
            // 捕本单地址：槽定长、元素就地建成后永不搬运，地址恒稳。
            if (!slot->start([this, resume, item = &*slot](std::shared_ptr<const Collector> c)
                             {
                                 if (detached_)
                                     return;                // 本器正在析构：铃只静默
                                 item->settle(std::move(c)); // ① 本单保存
                                 if (--pending_ == 0)        // ② 本器判齐
                                     resume(package());      // ③ 收集 → 提交 + 恢复
                             },
                             lock))
                return false;
            ++pending_;
        }
        return pending_ > 0; // 空名单：无单可等
    }

    // 收集 [主]：各单自记的结果按下单序成表（结果序 = 名单序）。
    [[nodiscard]] RunResults package() const
    {
        RunResults out;
        out.reserve(slots_.size());
        for (const std::optional<RunItem> &slot : slots_)
            out.push_back(slot->result());
        return out;
    }

    // 声明序即析构序的反面：slots_ 最后声明 ⇒ 最先析构（撤单），此时上面两个标量仍在——撤单
    // 同步射出的铃读得到 detached_。挪动本成员即破此。
    bool detached_ = false; // [仅主] 本器已进入析构：诸铃止步
    int pending_ = 0;       // [仅主] 在飞计数：归零 = 采齐
    std::vector<std::optional<RunItem>> slots_;
};

