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

// ── 等待器三家（TryLock / SleepAwaiter / RunAwaiter）各自独立、不共享基类。共同形状（约定）：
//    · await_ready 恒 false——完成通道唯一，"本就无等待"走 await_suspend 返 false 支；
//    · one-shot 门住格内（AwaitCell::fire = exchange 仲裁）：谁先夺到续体谁恢复，后到打空静默；
//    · 到点路必存在、挂起不永眠：Sleep 成员表；Run 靠 Device 看门狗（周期重试，不促醒）+
//      三出口（交付 / 用户停 / 断联级联），不冻结；
//    · 结局编码：出生态 = 没成（Sleep status_ = Aborted 兜底不可达；Run 账本全单空份额——拒收
//      即此），恢复路写终值；
//    · 小灶只认格的弱份额（不认等待器）：promote 成即证格活、promote 空即静默作废；促发后
//      本格由该强份额续命，故"resume 之后碰成员"不再是 UAF；Device 侧迟到投递另有交换门作废；
//    · 拷贝 / 赋值 delete（co_await 全表达式临时量，不可搬运；const 强份额成员自动焊死赋值门）。
// **共享肉在格不在器**：机制（续体门 / 促发）抽进 AwaitCell，等待器三家仍各自独立写实——
// TryLock 从不挂起、三家协议本就不齐，抽等待器基类无肉可分（四十五裁"等待器继承体系全删"仍立）。

// ============================================================
// AwaitCell<Derived> — 一次等待的**独立寿命状态格**（等待器的子对象，shared 持有）。
// 解的是长期两难：
//   ① 恢复协程绝不能依赖等待器活着——resume 同步跑协程，可能连等待器一并带走（踩踏）；
//   ② 又不能与等待器全然脱钩——续体是哪个等待器交出来的，就得在"它仍在挂起"的语境里促发。
// 解法 = 把**挂起期的全部可变状态**（续体 / 结局 / 账 / 名单 / 在飞计数）搬出等待器、独立寿命化：
//   · 等待器持**唯一强份额**（const shared），一切外挂可调物只持 weak。等待器一死本格即亡 ⇒
//     迟到者 promote 到空、静默作废——**碰不到死等待器，更不可能误促发**（②由 promote 成败如实
//     回答，不再靠"促调只可能发生在挂起期间"那类结构论证）；
//   · promote 到的强份额持过整调 ⇒ 促发之后本格**仍然活着**：①那条"resume 之后不得再碰任何
//     成员"的铁律，就此降格为"碰到的一定是活对象"。
//
// **拉铃（Ringer）= 交付给外界的唯一形态**：makeRinger 把"promote + 干活"包成可调物，样板只此
// 一份——交出去的东西天生认死本格寿命，写不出裸 this 的小灶。三类去处：设备的完成回调、令牌的
// 取消回调、表的到点回调。
// **促发权不随铃走**：fire 是 protected，只有格自己在"该结束了"的那一刻按（多任务格尤其如此
// ——单支拉铃响不等于该恢复协程，得等全名单收齐；促发与提交的先后由各格的收口方法焊死，见
// SleepCell::finish / RunCell::settle）。续体因此不外泄：等待器不再持 h_，**fire 是全文件唯一
// resume 站点**。
// CRTP + enable_shared_from_this：拉铃取的是**具体格**的弱份额（fn 直接收 Derived&），格遂无须
// 由外人把自己的弱份额递回来。注意 weak_from_this 在构造期不可用——本类诸口均在构造之后调。
// ============================================================
template <typename Derived>
class AwaitCell : public std::enable_shared_from_this<Derived>
{
public:
    // 登记续体 [主]：挂起成立时由等待器交入（拒收 / 不挂起路径压根不登记 ⇒ fire 恒打空）。
    void arm(const std::coroutine_handle<DeviceCoro::promise_type> h) noexcept { h_ = h; }

protected:
    AwaitCell() = default;  // 机制基类不单独成活
    ~AwaitCell() = default; // shared 持具体格、销毁经控制块删除器——非虚 + protected 封死裸删门
    // 态①：格是身份物（shared 拥有 / weak 观测），拷贝出来的副本天生无主——enable_shared_from_this
    // 的拷贝按设计让副本 weak 留空，那正是钥匙门要挡的破对象，故连拷贝这条旁路一并焊死。
    AwaitCell(const AwaitCell &) = delete;
    AwaitCell &operator=(const AwaitCell &) = delete;

    // 造格钥匙：具体格的 ctor 收它当首参——ctor 虽公开（make_shared 要得着），**钥匙型只有格族
    // 能名**，故外人调不动，格必经各自的 create 建、必被 shared 拥有。这条是拉铃的生死线：
    // weak_from_this 只在被 shared 接管后才有值，栈上摆一个格会让所有拉铃**静默空转**且不报错
    // ——遂把"别这么写"钉成"写不出来"。（收 private ctor + 裸 new 亦可，但要赔上两次分配与
    // 一个裸 new，故取钥匙。）
    struct Key
    {
        explicit Key() = default;
    };

    // 造一支拉铃 [主]：promote 成即以具体格调 fn（额外实参原样转交，故一支模板通吃无参小灶与
    // 携数据的完成回调）；promote 空即静默作废。**唯一的"把手伸出去"的方式**。
    template <typename Fn>
    [[nodiscard]] auto makeRinger(Fn fn)
    {
        return [w = this->weak_from_this(), fn = std::move(fn)](auto &&...args)
        {
            if (const auto cell = w.lock())
                fn(*cell, static_cast<decltype(args)>(args)...);
        };
    }

    // 门是否还在：结局仲裁的谓词（谁先看见门谁记账）。
    [[nodiscard]] bool armed() const noexcept { return static_cast<bool>(h_); }

    // 一次性促发 [主]：交换门仲裁——谁先夺到续体谁恢复，后到打空静默。**只在收口方法的最后
    // 一句按**（其后本格虽活，账已翻篇；违约不再是 UAF，只是逻辑走味）。
    void fire()
    {
        if (const auto once = std::exchange(h_, {}))
            once.resume();
    }

private:
    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽（全栈唯一住所）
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
// SleepCell — Sleep 的状态格：结局一枚。两支拉铃（到点 / 打断）同构唯结局异，由 finish 收口。
// ============================================================
class SleepCell final : public AwaitCell<SleepCell>
{
public:
    // 唯一建造口（见基类 Key）。
    [[nodiscard]] static std::shared_ptr<SleepCell> create() { return std::make_shared<SleepCell>(Key{}); }

    explicit SleepCell(Key) {} // 钥匙在手才建得成——外人无从名之

    // 造一支报结局的拉铃 [主]：交表 / 交令牌各一支，结局在造铃时定死。
    // 返回型钉死 std::function<void()> 而非 auto：泛型可变参可调物在 Qt 眼里"元数不可推导"，
    // connect 会把信号的全部实参塞进来——QTimer::timeout 是 private signal，尾巴上还挂着
    // QPrivateSignal 标签，于是拉铃会被以 2 个参数调用。定型即定元数（0），标签无处可塞。
    [[nodiscard]] std::function<void()> makeFinisher(const WaitStatus s)
    {
        return makeRinger([s](SleepCell &c) { c.finish(s); });
    }

    [[nodiscard]] WaitStatus status() const noexcept { return status_; }

private:
    // 收口 [主]：**提交在前、促发在后**，且门还在才记（后到者不覆写已定的结局）。
    void finish(const WaitStatus s)
    {
        if (!armed())
            return;
        status_ = s;
        fire(); // 最后一句
    }

    WaitStatus status_ = WaitStatus::Aborted; // 出生态 = 没等成（恒挂起成，实际必被拉铃改写）
};

// ============================================================
// SleepAwaiter — 协程定时等待（可打断）：单发 QTimer 成员即表（帧亡表亡）。
// 两支拉铃（**到点**投 Timeout 交 QTimer、**打断**投 Aborted 交令牌 rearm）都只认格的弱份额：
// 本器一亡格即亡，迟到的促调 promote 打空——表小灶本随成员表同灭（Qt 连接同灭），令牌小灶则
// 由此不再倚赖"促调只发生在挂起期间"的论证。
// 睡满 = Timeout（本等待器的"成功"就是超时）；被打断 = Aborted——二值即全集（无人交付、恒挂起成）。
// ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点 = 让一轮）。
// ============================================================
class SleepAwaiter final
{
public:
    // 表配置在 ctor 定死（cell_ 声明在前，此刻已在，weak_from_this 可用）。
    explicit SleepAwaiter(const int ms) : ms_(ms)
    {
        timer_.setSingleShot(true);
        timer_.callOnTimeout(cell_->makeFinisher(WaitStatus::Timeout));
    }
    SleepAwaiter(const SleepAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        cell_->arm(h);                                                   // 续体只进格内
        h.promise().enterAwait(cell_->makeFinisher(WaitStatus::Aborted)); // 打断铃，同构唯结局异
        timer_.start(ms_ > 0 ? ms_ : 0);                                 // 起表
        return true;
    }

    [[nodiscard]] WaitStatus await_resume() const noexcept { return cell_->status(); } // 结局由拉铃记好

private:
    const int ms_;
    const std::shared_ptr<SleepCell> cell_ = SleepCell::create(); // 唯一强份额（亡即销诸铃）
    QTimer timer_;                                                          // [仅主] 成员即表：帧亡表亡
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

// ============================================================
// RunCell — Run 的状态格：名单（一单 = 下单方式 + 在跑态 + 本单账）+ 在飞计数 + 令牌。
// **递交 / 撤单 / 合账三条机制全在格内**，等待器只剩 co_await 三口的转发。
// 与 Sleep 的差别正在促发权：**单支拉铃响不等于该恢复协程**——一单交付只记账，齐了才由 settle
// 按 fire。故拉铃里没有促发（下发给设备的东西不该带着恢复协程的权力），促发权留在格自己手里。
// ============================================================
class RunCell final : public AwaitCell<RunCell>
{
public:
    // 唯一建造口（见基类 Key）。
    [[nodiscard]] static std::shared_ptr<RunCell> create(std::vector<RunItem> items)
    {
        return std::make_shared<RunCell>(Key{}, std::move(items));
    }

    RunCell(Key, std::vector<RunItem> items) : items_(std::move(items)) {} // 钥匙在手才建得成

    // ① 逐单递交 [主]：**全有全无**。true = 全员在跑、可挂起；false = 拒收（已撤已启动者）或
    // 空名单（无单可等）——两路都不挂起，未成之单留出生态空份额。
    [[nodiscard]] bool startAll(std::weak_ptr<DeviceLock> lock)
    {
        lock_ = std::move(lock); // 一帧一令牌：全名单共用一把（TryLock 本就如此），弱持不成环
        for (RunItem &item : items_)
        {
            // 本单的拉铃：促发权不随铃走——铃只把成品交回本格记账（末单归零由 settle 按 fire）。
            // 捕本单地址：promote 成即证名单还在（items_ 建成后不再增删，元素地址恒稳）。
            if (item.start(makeRinger([it = &item](RunCell &c, std::shared_ptr<const Collector> data)
                                      { c.settle(*it, std::move(data)); }),
                           lock_))
            {
                ++pending_;
                continue;
            }
            revokeAll(); // 拒收：撤已启动者（未启动者天然 no-op，无部分区间、无逆序下标）
            return false;
        }
        return pending_ > 0;
    }

    // 造取消拉铃 [主]：交令牌 rearm。取消 = 撤单；末单撤下时由 settle 促发（本铃不碰促发权）。
    // 返回型钉死（同 SleepCell::makeFinisher 的理由：定型即定元数）。
    [[nodiscard]] std::function<void()> makeCanceller()
    {
        return makeRinger([](RunCell &c) { c.revokeAll(); });
    }

    // 汇总各单自记的结果（递交序 = 结果序）。恢复路必经此口，各单账此刻皆已定。
    [[nodiscard]] RunResults results() const
    {
        RunResults out;
        out.reserve(items_.size());
        for (const RunItem &item : items_)
            out.push_back(item.result());
        return out;
    }

private:
    // 收口 [主]：**提交在前、促发在后**——记本单账 + 销账，末单归零才按门。回调全在 [主]
    // （Device 交付 / 停止皆主线程），计数免原子。
    void settle(RunItem &item, std::shared_ptr<const Collector> data)
    {
        item.settle(std::move(data));
        if (--pending_ == 0)
            fire(); // 最后一句
    }

    // 撤单 [主]：逐单摘出在跑权 + 停机——取消拉铃与拒收回滚共用一口。
    // **对中途促发免疫**：末单撤下即结账促发（协程可能当场恢复、甚至再起新 run），而已结之单的
    // revoke 恒 no-op（结账即销单），循环后半程碰不到任何活 run；本格由拉铃的强份额续命。
    void revokeAll()
    {
        for (RunItem &item : items_)
            item.revoke(lock_);
    }

    std::vector<RunItem> items_;     // 名单（全程存活；地址稳定是拉铃捕本单地址的前提）
    std::weak_ptr<DeviceLock> lock_; // [仅主] 全名单共用的令牌（弱持——强持即自持环）
    int pending_ = 0;                // [仅主] 在飞计数：末单归零促发
};

// ============================================================
// RunAwaiter — "一批 run"的协程面（名单进、结果单出）：任意型号、任意数量，单台即一单名单
// （糖构造保留旧拼写）。真身全在各 Device（start 安置状态 / 看门狗换斗重试 / stop 撤除促发）
// 与状态格 RunCell（递交 / 撤单 / 合账），本器只是 co_await 协议壳 + 一支强份额：
//   const auto rs = co_await RunAwaiter(dev, XxxSpec{...});            // 单台
//   const auto rs = co_await RunAwaiter({{daq1, s1}, {gmb, s2}});      // 混编名单（结果与名单同序）
//   if (!allReady(rs)) co_return false;
// 锁：协程唯一令牌通用全名单（TryLock 本就把全员锁在同一令牌名下——一帧一令牌）。
// TODO(官邸 Spec 族落地)：调用点现造具体 XxxSpec；本类已就位。
// ============================================================
class RunAwaiter final
{
public:
    explicit RunAwaiter(std::vector<RunItem> items) : cell_(RunCell::create(std::move(items))) {}

    // 单台糖：旧拼写 RunAwaiter(dev, XxxSpec{...}) 原样可用（一单名单）。
    template <typename DeviceT>
    RunAwaiter(DeviceT &dev, typename DeviceT::SpecType spec)
        : RunAwaiter(std::vector<RunItem>{RunItem(dev, std::move(spec))}) {}

    RunAwaiter(const RunAwaiter &) = delete;

    bool await_ready() const noexcept { return false; }

    // 全员就位才挂起：① 递交（全有全无）→ ② 记续体（只进格内，此后至挂起完成无促发路）→
    // ③ 登记取消小灶（只认格的弱份额）。递交失败即不挂起，账已由各单自记。
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        auto &p = h.promise();
        if (!cell_->startAll(p.lock_)) // ①
            return false;
        cell_->arm(h);                        // ②
        p.enterAwait(cell_->makeCanceller()); // ③ 取消 = 撤单；末单撤下即促发
        return true;
    }

    [[nodiscard]] RunResults await_resume() const { return cell_->results(); }

private:
    const std::shared_ptr<RunCell> cell_; // 唯一强份额：本器一死本格即亡，外挂 weak 当场过期
};
