#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include <QTimer>
#include "Device/DeviceBase.h" // DeviceBase / DeviceLock + 设备类型

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器三家。
// 把设备栈的寿命形状 API 翻译成 `co_await RunAwaiter{...}` 一行（单台或任意型号名单）；面向
// 调用方，对编排零认知——RUNManager 只是第一个消费者。
// 等待器只管**一次**等待：Run 交回收齐的斗（空份额 = 没成），Sleep 交结局二值。run 的可靠性是
// Device 内政（看门狗换斗重发，超时不出协程）——协程循环只为多帧 / 业务节拍，不为重试。
//
// 三方分工（关键：谁触发 resume 的对象必须活得比 resume 久）：
//   · 等待器（co_await 临时量）——只剩 co_await 三口 + 一支状态格的强份额；Sleep 自带表，
//     Run 把表 / 重试 / 撤除全托 Device；
//   · 状态格（AwaitCell 及其两个具体格，shared 子对象）——挂起期的全部可变状态住这里，外挂
//     小灶只持 weak：等待器亡即格亡、promote 打空，**寿命安全成为形式属性**，不再靠"促调只
//     可能发生在挂起期间"的结构论证；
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

        // 变量取消槽：**每次挂起前由等待器写入槽里的铃**（换弹处只此一个——令牌那边是常量份额）。
        // 独立寿命的小格而非帧内成员：令牌与本协程各持一份，令牌遂**不必碰帧**，悬空结构性不成立
        // （详见 DeviceLock 类注）。份额终身不换手（const），换的是里面那支铃：
        //   · 唯一写者 = AwaiterBase::await_suspend 交出的槽引用（钩子就地赋值 / 覆写默认）；
        //   · 空 = 当前无等待可打断；清理与 lock_ 同在 final_suspend。[仅主]
        const std::shared_ptr<std::function<void()>> cancel_ = std::make_shared<std::function<void()>>();

        // 试锁：局部造令牌、逐台试锁——失败路 return 即局部令牌析构，已锁部分 weak 当场
        // 过期自动结清（lockMatches "过期 ≡ 空"，零通知）；全员成功才 move 入住 lock_。
        // 名单收 vector 而非变参：TryLock 是具体非模板类，构造期即把设备族收成 DeviceBase&
        // 名单持有（reference_wrapper：读作引用、底下是指针，声明与调用点皆无裸 *），到此
        // 已是现成 vector。设备终存 weak，凭据隐转弱形流通。[仅主]
        bool acquire(const std::vector<std::reference_wrapper<DeviceBase>> &devs)
        {
            // 令牌 = 身份 + 本协程取消槽的一份常量份额（转发即读槽，无 lambda、不碰帧）。
            auto token = std::make_shared<DeviceLock>(cancel_);
            const std::weak_ptr<DeviceLock> id = token; // 传递即弱：递出去的自始至终不保活
            for (DeviceBase &d : devs)
                if (!d.tryLock(id))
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
            if (const auto lock = h_.promise().lock_) // 空 = 未持锁（挂起 ⇒ 已过锁门 ⇒ 非空；判空为裸跑协程留门）
                (*lock)(); // ① 优雅退出（收掉当前挂起的等待）
        h_.destroy();      // ② 释放帧
    }

    // 帧已结束（co_return 后停在 final_suspend）。"槽空闲"的另一半（判空）归包装持有者。
    [[nodiscard]] bool done() const { return h_.done(); }

private:
    const std::coroutine_handle<promise_type> h_; // 构造即持活帧，终身不换手
};

// ── WaitStatus：**Sleep 等待器专属**的结局二值（原四值住底座 UniqueFn.h，随"结局即载荷"退居
//    此处——Device 已不认识它，底座遂不必再托管）：
//      Timeout — 睡满（本等待器的"成功"就是它）
//      Aborted — 挂起中被打断（取消 / 断联）
//    run 路无结局枚举：交付 = 收齐的斗（份额非空），没成 = 空份额，状态即数据不设两份账；
//    原 Ready/Rejected 两值随之消亡（Timeout 对 run 本就不可达——看门狗内政化重试；拒收在
//    await_suspend 当场即知，不绕结果单）。
enum class WaitStatus
{
    Timeout,
    Aborted,
};

// ── 等待器三家（TryLock / SleepAwaiter / RunAwaiter）。共同形状（约定）：
//    · await_ready 恒 false——完成通道唯一，"本就无等待"走 await_suspend 返 false 支；
//    · one-shot 门住格内（AwaitCell::fire = exchange 仲裁）：谁先夺到续体谁恢复，后到打空静默；
//    · 到点路必存在、挂起不永眠：Sleep 成员表；Run 靠 Device 看门狗（周期重试，不促醒）+
//      三出口（交付 / 用户停 / 断联级联），不冻结；
//    · 结局编码：出生态 = 没成（Sleep status_ = Aborted 兜底不可达；Run 账本全单空份额——拒收
//      即此），恢复路写终值；
//    · 小灶只认格的弱份额（不认等待器）：promote 成即证格活、promote 空即静默作废；促发后
//      本格由该强份额续命，故"resume 之后碰成员"不再是 UAF；Device 侧迟到投递另有交换门作废；
//    · 拷贝 / 赋值 delete（co_await 全表达式临时量，不可搬运；const 强份额成员自动焊死赋值门）。
// **只写格，不写器**：机制（续体门 / 促发 / 造铃）抽进 AwaitCell、挂起定式（持格 + co_await
// 三口 + arm 时机）收进唯一的泛型 Awaiter——新增一种等待 = 写一个格 + 一行 using 别名。四十五裁
// "等待器继承体系全删、待重抽基类"的后半句至此兑现，且抽出来的是模板不是继承体系。TryLock 不
// 入伙：它从不挂起、无格无续体，形制本就不齐（同 Handle 四原语判例：能否具名由语义定，不由整
// 齐定）。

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
    // 按需自理（见 RunAwaiter 的账本：由它自封的拉铃强持）。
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
// SleepAwaiter — 协程定时等待（可打断）：单发 QTimer 成员即表（器亡表亡，绝无迟到 fire）。
// 采集数据 = 结局一枚（DataT = WaitStatus），无账可攒：到点铃只是"调一次 Resumer"投 Timeout；
// **打断路一行不写**——出生态就是 Aborted，基类的默认取消槽（Resumer 绑出生态）恰是正解。
// 两条路谁先夺到门谁恢复。
// 睡满 = Timeout（本等待的"成功"就是超时）；被打断 = Aborted——二值即全集（无人交付、恒挂起成）。
// ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点 = 让一轮）。
// 后到的那支铃仍会写一次结局，但那发生在协程已恢复之后（await_resume 在 resume 内同步取完值），
// 观察不到——故不为它另设仲裁位。
// ============================================================
class SleepAwaiter final : public AwaiterBase<WaitStatus>
{
public:
    explicit SleepAwaiter(const int ms) : AwaiterBase(WaitStatus::Aborted), ms_(ms) // 出生态 = 没等成
    {
        timer_.setSingleShot(true);
    }

private:
    // 挂起钩子（基类 NVI 调用）：挂两支铃 + 起表。恒挂起成。
    bool onSuspend(const Resumer &resume, const std::weak_ptr<DeviceLock> &) override
    {
        // 只挂到点铃；**取消路一行不写**——出生态就是 Aborted，基类被打断时直接开门恢复即正解。
        // 铃身即"调一次 Resumer"，且**必须是定元数的可调物**：泛型可调物（如 [resume](auto &&...)）
        // 在 Qt 眼里"元数不可推导"，connect 会把信号的全部实参塞进来——QTimer::timeout 是 private
        // signal，尾巴上还挂着 QPrivateSignal 标签，铃遂会被以 2 个参数调用。
        timer_.callOnTimeout([resume] { resume(WaitStatus::Timeout); }); // 到点铃
        timer_.start(ms_ > 0 ? ms_ : 0);                                 // 起表
        return true;
    }

    const int ms_;
    QTimer timer_; // [仅主] 成员即表：器亡表亡（挂起期恒活）
};

// ── RunAwaiter 的单台结果 = **收齐的那只斗**，仅此（名单结果 = 与递交同序的 vector）。
// 结局即载荷（**原 RunResult 二员结构体已消亡**）：份额非空 ⟺ 这一单成了；空 = 没成——拒收 /
// 打断 / 断联三路同形，无消费者需要区分（调用点历来一句话收摊；拒收的诊断在 await_suspend 当场
// 最准，还知道是哪台）。出生态即空份额，恰是既定的"出生态 = 没成"，无须另设枚举表达。
// 载荷是收集器份额而非字节成品：成品形制是型号知识（帧型攒 QByteArray、到位型攒实测角），
// 压进统一的"字节成品"是有损硬凑——故本层只搬份额、不认成品类型（见 UniqueFn.h Collector）。
// 取材归使用端（代客解引用禁令：判空 / 下行转型 / 读口全在这一端）：
//   if (const auto c = std::dynamic_pointer_cast<const HfnlCollector>(rs[0])) ... c->frame();
// 转型失败返空 = 结构性可查（Collector 因 feed 虚而是多态类型，dynamic_cast 可用；冷路一次）。
using RunResults = std::vector<std::shared_ptr<const Collector>>;

// 聚合谓词：全员交付才算齐（协程按此 break / co_return；空名单空账 = vacuous true）。
[[nodiscard]] inline bool allReady(const RunResults &results)
{
    for (const auto &c : results)
        if (!c)
            return false;
    return true;
}

// ============================================================
// RunItem — 一单采集的**绑定件**（调用点拼写 `{dev, spec}`）：一台设备 + 一份规格，装订成一支
// 启动闭包。形制 = **构造函数模板 + 无名闭包 = 模板擦除**（类型擦除的构造期形态）：模板参数只
// 活在 ctor 那一瞬，出口只剩非模板词汇（DeviceBase * / DoneFn）——对仗 stop 侧的虚口擦除
// （见 DeviceBase::stop 注）。本件不上提设备层：它另一半是**账**（settle/result_ = 四十九裁
// "账随单走"的落点），而"一单"只对名单持有方成立——剥账则平行账本复活，带账则设备层住着
// 等待器的账本行。设备具体型在此就地擦除——"任意型号的名单"是持有点无法具名具体型的地方，正是擦除
// 的合法居所（无名闭包）；等待器遂能以运行期名单驱动任意型号、任意数量的组合。
// **一单三件全在本件**：怎么启动（start_ 闭包）、在跑态（dev_ = 擦净型的那台，收尾只认锁层
// 虚口 stop，无须再擦一次型）、本单账（result_，出生态空份额 = 没成）。曾把在跑态另存一只
// `vector<optional<RunGuard>>` 与 items_ 下标对应——那正是被 RAII 外衣盖住的平行账本，与当年
// 的 results_ 同病；态与账都回到单上后，等待器只剩一个容器，"结果序 = 递交序"从下标约定变成
// 结构事实。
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

    // 递交（一次性：规格 move 交割——等待器恰调一次）：收下即**就地落座在跑态**——擦净型的
    // 设备就留在本单身上（dev_），不外流、不另存一处。返回是否收下（false = 拒收）。
    [[nodiscard]] bool start(DoneFn done, const std::weak_ptr<DeviceLock> &lock)
    {
        dev_ = start_(std::move(done), lock);
        return dev_ != nullptr;
    }

    // 撤单 [主]：摘出在跑权 + 停机。未启动 / 已撤 / 已交付三态皆 no-op——**一次性由 exchange
    // 结构化**（不倚赖 Device::stop 自身的幂等，虽然它也幂等），故对交付 / 取消 / 拒收回滚三条
    // 出路一视同仁，无须分辨死法。撤单归本件（对仗 start：怎么启动、怎么撤，同一处知道）。
    void revoke(const std::weak_ptr<DeviceLock> &lock)
    {
        if (DeviceBase *const dev = std::exchange(dev_, nullptr))
            dev->stop(lock);
    }

    // 结账 [主]：本单账记在本单身上（回调捕本件地址直调——**不认下标**，遂无平行账本）。收的
    // 就是结局本身（空份额 = 没成），无枚举可记。**结账即销单**（在跑态一并清）：已结的单再
    // revoke 恒 no-op——这条使撤单循环对"中途促发"天然免疫，否则末单结账促发后协程可能当场在
    // 同一台设备上再起新 run，而循环后半程的 revoke 会把那个新 run 停掉。
    void settle(std::shared_ptr<const Collector> c)
    {
        dev_ = nullptr;
        result_ = std::move(c);
    }

    // 递份额原物（判空 / 取材归使用端）。
    [[nodiscard]] const std::shared_ptr<const Collector> &result() const noexcept { return result_; }

private:
    std::function<DeviceBase *(DoneFn, const std::weak_ptr<DeviceLock> &)> start_;
    DeviceBase *dev_ = nullptr;               // [仅主] 在跑态：非空 = 已启动未撤（擦净型的那台）
    std::shared_ptr<const Collector> result_; // [仅主] 本单账：出生态空 = 压根没挂起成
};

// RunLedger — 一批 run 的**在飞账本**（不是采集数据）：名单 + 在飞计数。
// 由 RunAwaiter 自封的拉铃**强持**（诸铃活它就活）：故等待器先死不影响记账与撤单，末单促发后
// 撤单循环仍在跑也无碍——账本的寿命与恢复一事彻底无关，谁也不会经它误促发。
// 名单一单 = 下单方式 + 在跑态 + 本单账；建成后不再增删，故铃捕本单地址恒稳。
struct RunLedger
{
    std::vector<RunItem> items;
    int pending = 0; // [仅主] 在飞计数：末单归零 = 采齐，可打包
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
//   if (!allReady(rs)) co_return false;
// 出生态 = N 个空份额（全没成）：一单未启动的拒收路径不挂起、直接取果，结果照样是 N 个"没成"，
// 绝不会退化成"空名单 vacuous 成功"。
// 锁：协程唯一令牌通用全名单（TryLock 本就把全员锁在同一令牌名下——一帧一令牌），弱持不成环。
// TODO(官邸 Spec 族落地)：调用点现造具体 XxxSpec；本器已就位。
// ============================================================
class RunAwaiter final : public AwaiterBase<RunResults>
{
public:
    explicit RunAwaiter(std::vector<RunItem> items)
        : AwaiterBase(RunResults(items.size())), // 出生态：N 个空份额 = 全没成
          ledger_(std::make_shared<RunLedger>(std::move(items), 0))
    {
    }

    // 单台糖：旧拼写 RunAwaiter(dev, XxxSpec{...}) 原样可用（一单名单）。
    template <typename DeviceT>
    RunAwaiter(DeviceT &dev, typename DeviceT::SpecType spec)
        : RunAwaiter(std::vector<RunItem>{RunItem(dev, std::move(spec))}) {}

    // **撤单归析构**：谁发出去的单谁自己收。被打断时协程先恢复、随即走出 co_await 全表达式而
    // 析构本器——**临时量的析构必早于下一条语句**，故设备停机必先于协程的下一步（它若紧接着
    // 又对同一台设备下单，也绝不会被这次撤单误伤）。交付路 / 拒收路的单早已结账，revoke 恒
    // no-op（结账即销单），故三条出路一视同仁、无须分辨死法。
    // 撤单触发的结账走各单自己的铃：账本由铃强持，此刻等待器虽在析构，账本与组合都还活着。
    ~RunAwaiter() { revokeAll(*ledger_, lock_); }

private:
    // 挂起钩子（基类 NVI 调用）：① 逐单递交（全有全无）→ ② 登记取消铃。
    // 返 false = 拒收 / 空名单：基类据此不置续体、不挂起——递交期末单的打包照常提交数据（门空
    // 不促发），await_resume 紧接着取果，故拒收路径的结果如实。
    bool onSuspend(const Resumer &resume, const std::weak_ptr<DeviceLock> &lock) override
    {
        lock_ = lock; // 存起来给析构撤单用（一帧一令牌，弱持不成环）
        RunLedger &led = *ledger_;
        for (RunItem &item : led.items)
        {
            // 本单的拉铃：**强持账本**、只记账；末单归零才打包 + 促发（Resumer 只在那一刻现身）。
            if (item.start([resume, book = ledger_, it = &item](std::shared_ptr<const Collector> c)
                           {
                               it->settle(std::move(c));
                               if (--book->pending == 0)
                                   resume(package(*book)); // 采齐 → 打包 → 提交 + 恢复
                           },
                           lock))
            {
                ++led.pending;
                continue;
            }
            revokeAll(led, lock); // 拒收：撤已启动者
            return false;
        }
        if (led.pending == 0) // 空名单：无单可等
            return false;
        return true;
    }

    // 打包：各单自记的结果按递交序成表（结果序 = 名单序）。
    [[nodiscard]] static RunResults package(const RunLedger &book)
    {
        RunResults out;
        out.reserve(book.items.size());
        for (const RunItem &item : book.items)
            out.push_back(item.result());
        return out;
    }

    // 撤单：逐单摘出在跑权 + 停机（未启动 / 已撤 / 已交付皆 no-op，见 RunItem::revoke）。
    static void revokeAll(RunLedger &book, const std::weak_ptr<DeviceLock> &lock)
    {
        for (RunItem &item : book.items)
            item.revoke(lock);
    }

    std::weak_ptr<DeviceLock> lock_;          // [仅主] 本帧令牌的弱形（挂起时存下，析构撤单用）
    const std::shared_ptr<RunLedger> ledger_; // 在飞账本（诸铃亦强持，寿命与恢复无关）
};
