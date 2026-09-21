#pragma once
#include <algorithm> // ranges::all_of（判齐谓词）
#include <concepts>  // derived_from（TryLock 变参形的钉扣）
#include <coroutine>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QString>
#include <QTimer>
#include "Device/DeviceBase/DeviceBase.h" // DeviceBase / DeviceLock + 设备类型
#include "Device/DeviceBase/SoleOwner.h"  // 独持强份额、只交弱观测（组合与账本共用的形制）

// ============================================================
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器三家。
// 把设备栈的寿命形状 API 翻译成 `co_await RunAwaiter{...}` 一行（单台，或同族任意型号名单）；面向
// 调用方，对编排零认知——任务对象 AcqTask 与设备页的控制协程都是它的消费者。
// 等待器只管**一次**等待，交出的果一律"出生态即没成"（`AwaiterBase<DataT>` 对 DataT 的唯一
// 约定）：TryLock 交**本帧令牌**（空 = 没锁上）、Sleep 交 bool、Run 交回收齐的那批斗（有空格
// = 没成）。run 的可靠性是 Device 内政（看门狗换斗重发，超时不出协程）——协程循环只为多帧 /
// 业务节拍，不为重试。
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
        // 锁令牌：**出生即备**（身份 + 取消槽两件一体，见 DeviceLock），收尾即自杀。
        //   · 身份：控制块即 identity——设备 lockMatches 比对、weak 观测的就是它；
        //   · 取消入口：调它 = 摇槽里那支铃 = 打断当前挂起的那次等待；
        //   · **换弹权**：本处是全栈唯一的**非 const** 份额，故只有 await_suspend（经 p.lock_）
        //     换得了弹——设备一侧持的是 weak_ptr<const DeviceLock>，promote 出来也只调得动 ring。
        //   · 唯一 reset 点 = final_suspend（"放锁 = 令牌自杀"：临死促调归还回执，各设备
        //     就地清槽并喊「空闲」；done 帧滞留不占设备）。
        // 出生即备而非试锁时才造：**试锁遂不必碰 promise**，TryLock 拿钩子给的弱形去发牌即可
        // （见其类注）；副作用是裸跑协程（从不试锁）也有令牌，于是 ~DeviceCoro 也能体面打断
        // 它的等待——从前那种"无令牌 ⇒ 直接拆帧"的粗暴路径随之消失。[仅主]
        //
        // ── 否决案：把锁的**所有权**挪给协程体（2026-09-02 评估，不做）─────────────
        // 原提案含两件事，**一件已采纳、一件否决**，勿混：
        //   · **已采纳**：取消槽并入令牌（原先是与本 promise 共持的一份独立寿命 shared 小格）。
        //     换弹权改由 const 把守，见 DeviceLock 类注——比原先的"槽私有"更硬；
        //   · **否决**：锁由协程体创建并强持、promise 弱持或不持、锁再分强/弱两种
        //     （lockMatches 虚化）。理由三条：
        //       · 提案主张的收益"promise 的 this 不再被捕获"**本就不存在**——全栈无一处捕它，
        //         设备侧打断也早已不经协程帧（实测路径见 DeviceLock 类注）。提案描述的是
        //         四十七裁之前的旧形状；
        //       · **无锁挂起将不可打断**（功能性回归）：每次挂起靠 arm 换弹，那是打断的唯一
        //         通道；协程若可能没锁，就会出现"挂起成立却无人能打断"——Sleep 首当其冲；
        //       · **裸跑协程的可打断性会从结构保证降级为调用点纪律**（每条协程体首行都得记着
        //         造锁），恰是本层一路在消灭的东西。
        //     强/弱锁二分亦不必要：lockMatches 的 expired() 短路已经给了"未被锁 ⇒ 任意匹配"
        //     （无锁启动正是靠它）。该二分只在"promise 不持锁 ⇒ 锁可能为空"之后才需要，而那是
        //     提案自己制造的问题。
        // **留此记录以免同一条推演再走一遍**；也记着别把两件事重新捆回一起。
        //
        // ── 2026-09-21 复核（用户问"上层建筑改了这么多轮，出生即备还需要吗"）：**保留，但理由变窄了** ──
        // **用户裁定："现在不需要弱锁了"**——当年需要它是因为有**不加锁的协程**（设备测试那一类）；
        // 后来需求改了：要协程参与的任务一律加锁并占用设备，**所有的锁都是强锁**。故"裸跑协程也能
        // 体面打断"这条收益**今天零客户**（五条协程体首行都 TryLock、败即 co_return，此后不再挂起）。
        //
        // **同日用户再更正一条语义**：从前说"锁的寿命绑在协程帧上"是承重不变量——**现在不是了**。
        // 那份重原本承的是"设备能知道协程还在不在"，而那个上层用户已经没有了（打断走铃、放锁走回执，
        // 两条都不问协程死活）。今天的规矩是反过来的：**协程自己负责——它死的时候必须把自己停掉**，
        // 而那一句就写在下面的 ~DeviceCoro 里（先 ring 后 destroy）。设备侧的 weak 只剩比身份与摇铃。
        // 这个保证一眼看下去并不牢靠：它要**锁、等待器、协程帧、协程体**四者配合（协程体必须在
        // 等待器交回"没成"时 co_return）。用户的判断是**这层耦合消不掉**——从前试过给四者划清界限，
        // 结果是踩踏；C++ 协程这套基础设施本身就没给出更好的形状。故**不补**（补法见文末"待评估"）。
        //
        // 仍然保留，理由只剩结构性的两条：
        //   · `AwaiterBase::await_suspend` 对**每一次**挂起都 `p.lock_->arm(...)`——不只 TryLock，
        //     Sleep 与 Run 也是。令牌若可能为空，这行就得判空，而判空之后那条协程就不可打断了；
        //   · 改成"试锁时才造"必须让钩子够得着 promise，而钩子的签名 `(Resumer, weak 令牌)` 正是
        //     最小权限的兑现形式——为省一次 make_shared 把 promise 递出去，买卖不划算。
        // **已作废的第三条**：它曾是 `DeviceBase::tryLock` 见不到空令牌的唯一原因。同日用户裁定
        // 改由原语自保——`tryLock` / `releaseLock` 各加一个空判，**空令牌 = 没加锁 = 空动作**
        // （返 true、不落槽、不喊话），两口遂幂等。那条不变量从此不挂在本处。
        // 代价 = 每条协程一次 make_shared；协程按"每次开始任务 / 每次设备测试"起，不在任何热路径上。
        // **职责反而又多了一项**：令牌如今还揣着归还回执簿（放锁成为事件的落点，见 DeviceLock::enroll）。
        std::shared_ptr<DeviceLock> lock_ = std::make_shared<DeviceLock>();

        // 仅协程机器调用（标准保证至多一次，序于 initial_suspend 之前）；铸出的是唯一
        // 拥有者（~DeviceCoro 拆帧）。body 是 complete-class 上下文，可直接按值返回。
        DeviceCoro get_return_object()
        {
            return DeviceCoro{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; } // eager：调用即跑试锁

        // 一切完成路径的必经点（正常 co_return / 取消恢复后 co_return / 异常吞掉 / 试锁
        // 失败早退），且晚于体内局部量析构——**放锁点**：令牌自杀。
        // 令牌一死做两件事：①`~DeviceLock` 逐枚促调归还回执，各设备就地清槽并喊「空闲」
        // （**这才是放锁真正发生的地方**）；② 全设备 weak 同时过期（保险那一层，见 DeviceBase）。
        // **绕过路径（挂起中 destroy）殊途同归**：帧亡 → `lock_` 这个成员亡 → 同样两件事照做。
        // 令牌的寿命焊在帧上、无第二持有者，回执遂在**每一条**销毁路径上开火。
        std::suspend_always final_suspend() noexcept
        {
            // 令牌自杀：放锁（回执）与取消入口**同灭**。槽住在令牌里，故无须另行清空
            // ——从前那句 disarm() 随槽并入而消失。
            lock_.reset();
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
                lock->ring(); // ① 优雅退出（收掉当前挂起的等待）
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
// AwaiterBase — **等待器唯一的基类**（契约面向派生方）：把"安全提交 + 安全恢复"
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
    // 按需自理（见 RunAwaiter 的账本：本器自持强份额、诸铃只弱观测——与本类的 Cell 同一形制，
    // 也同一条寿命：两者都随等待器亡，迟到者 promote 打空即静默作废）。
    struct Cell
    {
        DataT data{}; // **出生态即"没成"**（DataT{} 的约定）：不挂起路径与被打断路径都如实有果
        std::coroutine_handle<DeviceCoro::promise_type> h{}; // one-shot 续体槽（全栈唯一住所）
    };

public:
    // ── Resumer：交给外界的唯一形态——**就是一支 lambda**（擦除成 std::function，不另立类型）。
    //    语义极简：**观测还在就提交数据并恢复协程**，观测没了就返回。它不问"该不该恢复"：那是
    //    调用方的事（多任务等待器自封拉铃攒账，攒齐了才打包调它一次；见 RunAwaiter）。
    //    擦除是刻意的：下游模块（设备的完成回调、令牌的取消回调、表的到点回调）**不必认识等待
    //    器、也不必认识本类**——收一个 std::function<void(bool)> 就够，组合的类型全程不外露。
    //    **结局的类型即 DataT**（2026-09-09 复活模板参数）：三家等待器要带回的东西各不相同
    //    ——试锁交**本帧令牌**、定时交 bool、一批 run 交那批成品。曾一度钉死成 bool（那时三家
    //    的实参清一色是 bool），代价是要带数据的只能**遮蔽** await_resume；如今两家都要带，
    //    遮蔽两次不如参数化一次。（五十裁·三续留下这个参数时写的正是"将来有等待器要带回数据
    //    时不必推倒重来"——那一天到了。）
    //    **DataT 的唯一约定：默认构造 = 没成。** 出生态即它，取消铃亦是它（`resume(DataT{})`）
    //    ——空令牌 / false / 空结果三者都天然满足，故"两条败路"不必各写一份开门代码。
    using Resumer = std::function<void(DataT)>;

    AwaiterBase(const AwaiterBase &) = delete;

    // 完成通道唯一："本就无等待"走 await_suspend 返 false 支，不设 ready 捷径。
    bool await_ready() const noexcept { return false; }

    bool await_suspend(const std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        auto &p = h.promise();

        // 现造一支 Resumer：只弱观测组合——提交在前、促发在后，交换门保证一次性。
        // "尚未挂起"（递交期回滚）时门本就是空的：此时数据照收，只是无人可促。
        const Resumer resume = [cell = cell_.weak()](DataT data)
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
        // **挂起成立之后**才登记取消铃——而"取消"无非就是**交一个'没成'再促发**，那正是
        // Resumer 本身的语义，故铃 = `resume(DataT{})` 一句，不必再手写一份开门代码
        // （DataT{} = 没成，是本类对 DataT 的唯一约定）。
        // （从前这里抄了一份与 Resumer 同形的开门逻辑，理由是"打断不必交数据、留住组合里当下
        // 那份即可"。出生态即 DataT{} 之后这条不再有意义：若已有人交过好结果，交换门早已关上，
        // 迟到的 `resume(DataT{})` 撞上空门即静默。两份同形代码遂并作一句。）
        // 收尾也不必管——**谁发出去的东西谁在自己析构里收**（见 ~RunAwaiter：协程一恢复就走出
        // co_await 全表达式，而临时量的析构必早于下一条语句，故设备停机必先于协程的下一步）。
        // 铃自足：只捕一份 Resumer（其内只弱观测组合），不碰等待器、不碰协程帧。
        p.lock_->arm([resume] { resume(DataT{}); });
        return true;
    }

    // 出生态即"没成"的那份数据（派生类在 ctor 里定），故不挂起路径与被打断路径都如实有果。
    // 取出 → 清门 → 交出，与 Resumer 对称：**两条出路都把门关上**。
    //   · 取出用 move：组合随本器即亡，数据大时（未来若有）没必要白拷一次；
    //     此后落到组合上的迟到写入（写进 moved-from 的数据）无害，且下一拍随组合一起亡。
    //   · 清门是**保险不是补漏**：促发路已由 Resumer 的 exchange 关过、不挂起路压根没开过门
    //     ——今日不可达。留它是为了将来谁在"开门"与"挂起"之间插进新路径时仍有兜底。
    [[nodiscard]] DataT await_resume() const
    {
        DataT data = std::move(cell_->data);
        cell_->h = {};
        return data;
    }

protected:
    AwaiterBase() = default; // 出生态 = 没成（由 Cell 的成员初值给，派生类无须逐个交代）
    ~AwaiterBase() = default; // 从不经基类销毁（等待器恒以具体型析构）——非虚 + protected 封死裸删门

private:
    // 挂起钩子（**私有纯虚**，NVI：可变点全私有虚，公开面只 co_await 三口）：递交 / 起表 /
    // 挂自家的铃；返 false = 不挂起。只给 Resumer 与令牌弱形——钩子要的只有这两样，故不递
    // promise（那会把 lock_ / final_suspend / 帧本身一并交出去，最小权限不成立）。
    virtual bool onSuspend(const Resumer &resume, const std::weak_ptr<const DeviceLock> &lock) = 0;

    // 唯一强份额：本器一死组合即亡，外挂诸铃的 weak 当场过期。
    // **`SoleOwner` 而非裸 `shared_ptr`**：那句"唯一"从前只靠 `const` + 注释撑着，而 `const`
    // 只焊死改指向、拦不住 `auto keep = cell_;`。如今拷贝/赋值/搬家四门皆封，对外只出 weak
    // ——"组合活不过本器"遂是类型说了算（见 SoleOwner.h）。
    const SoleOwner<Cell> cell_;
};

// ============================================================
// TryLock — 递交设备名单、逐台试锁，**并把本帧令牌交回协程体**。协程体首行：
//   `const auto lock = co_await TryLock{QStringLiteral("任务 A"), ptz_, daq_};`
//   `if (lock.expired()) co_return false;`   ← 空令牌 = 没锁上（结局即载荷，不另设 bool）
// **令牌为什么由本口交**（2026-09-09，`CurrentLock` 由此退役）：协程体确有直呼设备的口
// （族口 consume 不经 start 的闲忙门，要验锁），而令牌只有 promise 有。从前为此另立一个
// 恒不挂起的 `CurrentLock` 专门抄一份——可全部七个用法都紧跟在 TryLock 之后，那说明它要的
// 从来就是"刚锁上的这一枚"。基类复活 DataT 之后本口直接交回，多出来的那一步遂消失。
// 交的是 weak 且指向 const：既保不了活，也换不了弹（换弹权由 DeviceLock 的 const 把守）。
// 与两位同门同形（继承 AwaiterBase，只写一个 onSuspend）：试锁是**同步动作**，钩子当场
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
class TryLock final : public AwaiterBase<std::weak_ptr<const DeviceLock>>
{
public:
    // holder = 占用者名字（发起协程的一方给：设备页交"设备控制"，任务交任务名），逐台透传给 tryLock，只作显示
    // （2026-09-14 用户提议：谁占着写在锁上，界面现问即得，无状态维护负担）。
    template <typename... Devs>
        requires(std::derived_from<Devs, DeviceBase> && ...)
    explicit TryLock(QString holder, Devs &...devs) : holder_(std::move(holder)), devs_{devs...} {}

    // 运行期名单形（2026-09-14 多卡任务：卡数开始时才知道）。调用面用圆括号：`TryLock(名字, 名单)`。
    TryLock(QString holder, std::vector<std::reference_wrapper<DeviceBase>> devs)
        : holder_(std::move(holder)), devs_(std::move(devs))
    {
    }

private:
    // 挂起钩子（基类 NVI 调用）：逐台发牌，全员成功才交 true；恒返 false 不挂起。
    bool onSuspend(const Resumer &resume, const std::weak_ptr<const DeviceLock> &lock) override
    {
        for (DeviceBase &d : devs_)
            if (!d.tryLock(lock, holder_))
                return false; // 半途失败：出生态即空令牌，无须提交
        resume(lock);         // **成了就把本帧令牌交出去**——结局即载荷，不另设一个 bool
        return false;
    }

    const QString holder_;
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
class SleepAwaiter final : public AwaiterBase<bool>
{
public:
    explicit SleepAwaiter(const int ms) : ms_(ms)
    {
        timer_.setSingleShot(true);
    }

private:
    bool onSuspend(const Resumer &resume, const std::weak_ptr<const DeviceLock> &) override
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

// ============================================================
// RunOrder<FamilyT> — **一份单据，两格**：交给哪台设备、那一格斗。
// 它既是**入参**（构造等待器时填原型）也是**返回对象**（`await_resume` 交回整本，斗已换成成品）。
//
// **斗那一格只有一个（2026-09-10 二并一）**：下单时装原型，判齐后被成品顶替。从前是
// `{proto, result}` 两格同型，而**两个同型字段用位置编码一个状态**，正是本轮一路在删的东西
// （同 `RunResults::operator bool` 之于空态）。"我是原型还是成品"改由**斗自己答**——
// `Collector::settled()`，一只斗既是参数又是结果，那个区分本就该长在它身上。
// **原型的信息不会丢**：`makeSelf` 把 const 指示区照抄进新斗，故成品里本就带着"我下的什么单"
// （云台的指令角在自家 `meta_` 里）。我 09-09 说"留着第二格好比对指令角与实测角"，那条不成立。
//
// **两格都得是值/份额，不能是引用**：`RunAwaiter{daq, daq.acquire(sec)}` 里那支份额是**临时量**，
// 若斗那格写成 `const 族斗 &`，全表达式一结束就悬空。设备那格是引用则安全——设备由装配根值持有，
// 活得比任何一次 run 长。
//
// **结果住在单据里是 2026-09-10 的定案，此前被我否过一次**，理由是"迟到的铃会往已释放内存写"。
// 那条反对针对的是"单据是等待器的普通成员"，而本轮 `orders_` 自套 `shared_ptr`、诸铃弱观测
// ——寿命故事与从前那本独立账本一模一样，反对遂不成立。**换来的是一件真东西**：设备与它的结果
// 在返回值里**成对**，多卡同采时 `for (auto &o : r) o.dev.consume(lock, o.collector, …)`，
// 不必靠"下标与下单顺序对应"这种人的约定。
template <typename FamilyT>
struct RunOrder
{
    using ColT = typename FamilyT::CollectorBase;

    FamilyT &dev;                          // 交给哪台（族基引用；装配根值持有，寿命必长于本次 run）
    std::shared_ptr<const ColT> collector; // 下单时是原型，判齐后是成品（`settled()` 分辨两者）
};

// ── 一批 run 的账本就是**那本单据**，**不另立第二个类型**
//    （2026-09-09 原 `RunResults<ColT>` 退役；**2026-09-10 独立账本 `results_` 亦退役，并入
//    单据的第三格**）。前者曾是一层薄封装，全部身价在 `operator bool`——"全格皆满才算成"。而
//    **那一判等待器在促发之前必然已经做过**（铃逐格记账后要遍历一遍才决定促不促发），封装里那份
//    只是把同一件事在使用端重算一遍。
//    **省掉它不必另带一个 bool 位**：铃只在全满时把账本交出去，其余每条路（本单空份额 / 拒收 /
//    取消 / 空名单）交的都是 `{}`。于是 **空 ⟺ 没成** 结构性成立，判断只发生一次、且发生在它
//    本来就发生的地方。调用面遂是 `if (r.empty()) co_return false;`——与 TryLock 的
//    `lock.expired()` 同形：**结局即载荷，用载荷自己的空态表达没成，不另设一份账**。
//    取材归使用端不变：`std::dynamic_pointer_cast<const HfnlCollector>(r[0].collector)` 直写
//    （原 `as<C>(i)` 那点糖随类一并消失——全栈只有三处用它，而同文件里更多处本就直写）。
//    **两本账并作一本**（2026-09-10）：从前单据与账本是两个 shared 对象，各有一条寿命、各被弱
//    观测一次；如今**单据就是账本**——铃弱观测的、写的、扫的、交的是同一个对象。少一个概念、
//    少一次分配，且设备与它的结果在返回值里天然成对（多卡同采不必再靠下标对号入座）。

// ============================================================
// RunAwaiter<FamilyT> — 一批 run 的等待器：**下单 + 攒账 + 判齐 + 撤单**四件都在这儿。
//   if ((co_await RunAwaiter{gmb, gmb.collectorFor(g)}).empty()) co_return false;   // 单台，不取材
//   const auto r = co_await RunAwaiter<DAQDeviceBase>{{a, a.acquire(sec)},       // 多卡同采 join
//                                                    {b, b.acquire(sec)}};
//   if (const auto c = std::dynamic_pointer_cast<const HfnlCollector>(r[0])) ... // 再往型号取材
//
// **按族模板化（2026-09-09）**：`FamilyT` 是族基（GMBDeviceBase / DAQDeviceBase），账本元素型
// 由 `FamilyT::CollectorBase` 给出。这一步换掉了旧形制的 `RunOrder{DeviceBase&, StartFn}`
// ——那时本器是非模板类，"启动一次 run"要同时知道设备型与收集器型，非模板类存不下，只能擦成
// 一支闭包（`StartFn`，由 `Device::order` 唯一生产）。而**批量天然族内同质**（一台云台带多张
// 卡同时开采），族基本身就是可存的类型，闭包遂无处可用：单据由**行为**变回**数据**，
// `StartFn` / `Device::order` / `RunOrder` 三个词一起消失，"启动"退化成族口 `begin` 的一次虚调用。
// 混族同批因此不再可能——**那正是这笔交易付出去的东西**，而它零客户（曾只活在探针里）。
//
// **单据即账本，且只此一员**（2026-09-10）：`orders_` 是一支 `shared_ptr<Orders>`，本器独持强
// 份额、诸铃只弱观测。下单在 onSuspend、记账在铃、撤单在析构、交付在 await_resume——四件事同
// 一个对象。从前是"单据值持有 + 账本另开一份 shared"两员，两条寿命各被弱观测一次；并作一员
// 之后，铃弱观测的、写的、扫的、交的是同一个对象，**且设备与它的结果同住一格**。
// 诸铃**不捕协程帧上的任何东西**，寿命遂是形式属性而非论证。
// ============================================================
template <typename FamilyT>
class RunAwaiter final : public AwaiterBase<std::vector<RunOrder<FamilyT>>>
{
public:
    using ColT = typename FamilyT::CollectorBase;
    using Order = RunOrder<FamilyT>;
    using Orders = std::vector<Order>; // 单据即账本即 co_await 的产物（三位一体）
    // 基类是**依赖名**（随 FamilyT 变），故它的成员名不进本类的非受限查找——`Resumer` 要显式
    // 引进来才写得出 onSuspend 的签名。两位同门的基类不带依赖参数，无此手续。
    using Base = AwaiterBase<Orders>;
    using typename Base::Resumer;

    // 单台（最常见）：括号形，与 TryLock 收设备引用同形。
    RunAwaiter(FamilyT &dev, std::shared_ptr<const ColT> proto)
        : RunAwaiter({Order{dev, std::move(proto)}})
    {
    }

    // 多台 join：花括号名单形，同族任意型号任意台数（型号已擦到族基，名单天然同质）。
    // **本器独持强份额、诸铃只弱观测**——那一跳 promote 同时答"等待器还在吗"与"账本在哪"。
    RunAwaiter(std::initializer_list<Order> orders) : orders_(orders)
    {
    }

    // 运行期名单形（2026-09-14 多卡任务：卡数开始时才知道）。调用面用圆括号：
    // `co_await RunAwaiter<DAQDeviceBase>(orders)`——花括号会先试 initializer_list 那一口。
    explicit RunAwaiter(Orders orders) : orders_(std::move(orders))
    {
    }

    // 撤单 = **本器的政策所在**：诸单只管听令停机，"该不该停"由这里判——**判据是账**。
    // 有账必已收场（设备交付即自行拆机），无账则"可能还在跑、也可能早停了"，一律停一次。
    // 这是自觉的取舍：**热路径**（正常交付）一个 if 走完；**冷路径**多停一次的代价只是 Device
    // 再判一遍，而它幂等、验锁、防重入。用降低冷路径判断精度，换掉一个要处处同步的在跑标志位。
    // 停机走族口 `dev.stop(...)`（2026-09-12：族基补了停机口，不必再经 `device()` 绕一手；
    // `device()` 的客户遂只剩加锁那一处）。
    ~RunAwaiter()
    {
        for (const Order &o : *orders_)
            if (!o.collector->settled())    // 斗还没收齐 = 这一单没收场
                o.dev.stop(lock_); // 令牌由本器出示（一帧一枚，收在这儿）
    }

    // **await_resume 直接继承**（2026-09-09 基类复活 DataT 之后不再遮蔽）：本器的 co_await 值
    // 就是那批结果——**一支要么全满、要么空的名单**。**这就是"斗怎么传上来"的答案**：下行的是
    // 原型，上行的是 `start` 照原型现造、worker 喂满的**另一只**（两只结构性地不是同一个，见
    // DeviceBase.h::start）。整条链——
    //   worker CAS 摘状态 → `st->done(st->collector)` → 本器的铃写第 i 格（**逐格增量**攒）
    //   → 攒齐了整本交进基类的 Cell → 协程恢复 → await_resume 取出。
    // `orders_` 与 Cell 各司其职：前者是**攒**的地方（本器强持、诸铃弱观测，可乱序填第三格），
    // 后者是**交**的地方（一次性，随协程恢复取走）。二者不是两份账——攒的那本攒完即定，交的那
    // 份只被读一次。

private:
    // 判齐：**全格皆满才算这批成了**。提成具名静态的三个理由：
    // ① 铃里原本内嵌一个三行循环，把"判败 / 记账 / 判齐 / 促发"四件事的界限糊住了；具名之后
    //    铃恰好是四行，一行一件；
    // ② 它是**纯谓词**——不碰任何成员。`static` 把这一点变成编译器管的事，于是铃仍然一个成员
    //    都不捕（"铃不捕等待器"是本器寿命安全的根据，见类注）；
    // ③ 账本"满 ⟺ 这批成了"从此有唯一落点：`await_resume` 交出去的那支名单是空是满，与本口
    //    是同一条尺子。
    // **写成 find 而不是 all_of + 谓词**：`all_of` 收的是可调物，那就得现造一支 lambda 才有地方
    //    给元素起名；而**要找的东西本来就是"一个空格"**，`find` 收值，值就是 `nullptr`。于是
    //    正面语义（找不到空格 = 齐了）与算法选型对上，也不必为一个谓词开一个闭包。
    //    （`std::identity` 之类的现成谓词在此不可用：`shared_ptr::operator bool` 是 explicit，
    //    过不了 `boolean-testable` 那道约束。C++23 的 `ranges::contains` 更贴，但本工程是 C++20。）
    // **空名单在此不可达**（`onSuspend` 先挡了空名单 ⇒ 压根没有铃），故不为"空集恒真"另写
    //    特例；"没下单就谈不上成"那一判由账本恒空、调用面 `r.empty()` 承担。
    [[nodiscard]] static bool allSettled(const Orders &orders) noexcept
    {
        // 闭包在此回来了：谓词要**两跳**（解份额、再问斗），投影给不出这个形状。上一版靠
        // `find(orders, nullptr, &Order::result)` 免掉闭包，那是"空指针即未成"时的便宜；
        // 如今"成没成"由斗自己答，多一跳就多一支 lambda——换来的是单据少一格，划算。
        // 判空是防御：族口造的斗恒非空，而空原型会在 `begin` 处被拒收（转型不中 ⇒ 返 false），
        // 那条路压根挂不起来，故此处到不了空。
        return std::ranges::all_of(orders, [](const Order &o)
                                   { return o.collector && o.collector->settled(); });
    }

    // 挂起钩子（基类 NVI 调用）：逐单启动，**全有全无**。返 false = 不挂起。
    bool onSuspend(const Resumer &resume, const std::weak_ptr<const DeviceLock> &lock) override
    {
        lock_ = lock; // 记下本帧令牌：撤单时要出示
        if (orders_->empty())
            return false; // 空名单不挂起——否则无人可促，协程永挂（本行是结构性兜底）
        for (std::size_t i = 0; i < orders_->size(); ++i)
            // 本单的拉铃 = **判败 + 记账 + 判齐 + 促发**，四件都是编排层自己的事。
            // **空份额即当场判败**（全有全无）：一单没成，整批就没成，等齐余下诸单毫无意义。
            // 这条从前是隐性成立的——空份额只来自设备的 teardown，而 teardown 多半伴着
            // releaseLock 摇取消铃，于是协程照样被唤醒。但那是**倚赖别处顺手补一刀**：若哪天有
            // 一条 teardown 路径不摇铃，协程就会挂在那儿等一个永不到来的齐。写成显式判败即无关。
            // **不设在飞计数**：计数器要与"下单 / 结账"两处同步，而同步压力是白付的——名单是
            // 个位数（同时采集 2 台，10 台以内都该遍历），且计数器还会引入时序坑（若哪天设备在
            // start 内同步回铃，`--` 就跑在 `++` 前，计数变负、永远判不齐 = 协程永挂）。
            // 遍历对下单顺序、同步与否一概免疫。
            // **铃对账本弱持，且第一行就 promote**——这一跳同时回答两件事：等待器还在吗、账本
            // 在哪。二者本就是同一个对象的两个问法（账本是本器的成员），故**一次触碰即够**，
            // 不必给 Resumer 另开一个"探活"口去问一遍第一行已经答过的问题。
            // 早退的价值不是省那点开销，是**消掉"孤儿账本"这个状态**：账本从前被诸铃强持，
            // 等待器死后它还活着，迟到的铃会把记账 + 判齐整套活干进一本没人会读的账。如今
            // 账本的寿命恰是等待器的寿命，写进去的每一笔都必有人读。
            // （`resume` 自己那一跳 promote 仍在，那是给**外部持有者**的保险——设备的完成回调、
            //  令牌的取消铃、表的到点铃都只拿得到一支 Resumer，它们无从判断等待器死没死。
            //  本铃这一跳与它并非重复论证：本铃问的是账本，它问的是续体，只是二者同生共死。）
            if (!(*orders_)[i].dev.begin(
                    (*orders_)[i].collector, // 此刻它还是原型
                    [resume, ledger = orders_.weak(), i](std::shared_ptr<const ColT> c)
                    {
                        const auto orders = ledger.lock();
                        if (!orders)
                            return; // ⓪ 等待器已亡：无账可记、无人可促，迟到的铃就此作废
                        if (!c)
                        {
                            resume({}); // ① 空份额 = 本单没成 ⇒ 整批没成，不必等齐
                            return;
                        }
                        (*orders)[i].collector = std::move(c); // ② 记账：成品顶替原型
                        if (allSettled(*orders))            // ③ 判齐
                            resume(*orders); // ④ 齐了：整本提交 + 恢复（此后每单三格皆满）
                        // **③④ 这两处 `*orders` 不是"代客解引用"**（看着像，故留证）：
                        //   · `allSettled` 是**对值的纯谓词**，不是资源的消费者。铁律禁的是传递端
                        //     替接收端判空，而本口根本没有判空的业务——真收一份份额，它就得回答
                        //     "账本不存在算什么"，而唯一答得出的是 false，那就把"没有账本"与"还没
                        //     齐"混成一个值，是第二本账。而这问题上面第 ⓪ 行已经答过一次。
                        //   · `resume` 若改收份额，`DataT` 就成了 `shared_ptr<Orders>`：**协程从此
                        //     共持账本**，账本活过等待器——`SoleOwner` 刚保住的"账本寿命恰是等待器
                        //     寿命"会从内部被击穿。外层份额是**寿命机制**、内层的值才是**交出去的
                        //     东西**，两者合并即失守（同 `shared_ptr<Order[]>` 那一问的形状）。
                        // 铁律留下的唯一边界是"调用端自身的业务判断"，第 ⓪ 行那一跳 promote 正是它。
                    },
                    lock))
                return false; // 拒收：已启动者随本器析构撤单
        return true;          // 全员收下即挂起
    }

    // 诸单**即账本**（2026-09-10 两员并作一员）：**本器独持强份额，诸铃只弱观测**（与基类的
    // Cell 同一形制，同一个 `SoleOwner`）。一次分配；出生态那一格斗全是原型 = 全没成。
    // **强持只在本器**是刻意的——账本的寿命遂恰是等待器的寿命，"迟到的铃写进一本没人读的账"
    // 这个状态结构性不存在（见 onSuspend 那一跳 promote 的注）。从前这条只靠 `const` 加注释，
    // 如今由类型兜底。`Order` 有引用成员故不可赋值——本容器只构造、只遍历、只改斗那一格，
    // 不 assign 不 erase，够用。
    const SoleOwner<Orders> orders_;
    // 本帧令牌（弱持——强持即自持环）：onSuspend 收下、析构时出示。**一帧一枚故收在这儿**。
    // 未挂起过则为空，出示空令牌照样安全（设备侧验锁自会拒收或空转）。
    std::weak_ptr<const DeviceLock> lock_;
};

// CTAD：`RunAwaiter{gmb, gmb.collectorFor(t)}` 由第一实参定族（第二实参是非推导语境）。
// 名单形（`RunAwaiter<DAQDeviceBase>{{a, ...}, {b, ...}}`）须显式写族——花括号里是 Order 的
// 聚合初始化，推不出来。
template <typename FamilyT>
RunAwaiter(FamilyT &, std::shared_ptr<const typename FamilyT::CollectorBase>) -> RunAwaiter<FamilyT>;


// ============================================================
// 待评估：**给协程套一层"序幕 / 收尾"模板**（2026-09-21 用户提，先记形状与勘察结果，不做）
//
// 动机：五条协程体（AcqTask 三条 + 两张卡的测试协程）的头五行一模一样——
//   `const auto lock = co_await TryLock(名字, 名单); if (lock.expired()) { 记一条; co_return false; }`
// 而收尾（放锁）今天是隐式的（令牌随帧亡 → 回执）。用户设想的形状是把两头都收进模板：
//   帧创建 → **模板的序幕**（试锁 + 初始化）→ 业务块 → **模板的收尾**（归还）→ 帧亡。
//
// ══ 定稿形（2026-09-21 第三轮，用户把需求讲到了本质）══════════════════════════════
// **需求的本质不是"基类 + 虚函数"，是两件通用模块**：一个**能启动协程的准备模块**、一个
// **协程结束时调用的后处理模块**。顺序执行下它天然成立（准备 → 多态 → 后处理三次顺序调用）；
// 协程下被击穿，因为**协程函数返回不代表协程结束**，后处理没有落点。
// **落点就是 `promise_type` 自己**：
//     构造函数 / initial_suspend = 准备模块   （序于协程体第一条语句之前）
//     析构函数 / final_suspend   = 后处理模块 （**析构比 final_suspend 还全**：挂起中 destroy 也跑）
//
// **"没办法给 promise_type 传参"是误解**（用户一度以此判死刑，**已证伪**）：标准 [dcl.fct.def.coroutine]
// 明写——若 `promise_type` 有一个能接收**协程形参列表**的构造函数，编译器就用它，否则才退回默认构造；
// 成员协程还会把**隐式对象实参**排在最前。故东西从**签名**进去即可（用户说对的那半：协程帧确实
// 够不着函数体里的局部变量，所以只能从签名进、不能从体内捞）。
// 探针 `scratchpad/coroshape` 的 C / D 两节用**真的锁类型**跑通了整条路，形如：
//     struct promise_type {
//         promise_type(const QString &holder, const std::vector<std::reference_wrapper<DeviceBase>> &devs)
//             : devs_(devs) { for (DeviceBase &d : devs_) (void)d.tryLock(token_, holder); }  // 准备模块
//         ~promise_type() { for (DeviceBase &d : devs_) d.releaseLock(token_); }              // 后处理模块
//         std::shared_ptr<DeviceLock> token_ = std::make_shared<DeviceLock>();
//         std::vector<std::reference_wrapper<DeviceBase>> devs_; };
//     DeviceCoro 业务体(QString holder, 名单, ...) { /* 只有业务，没有序幕也没有收尾 */ }
// **半途试锁失败不必记账**：放锁对没锁上的那台是空动作（lockSlotEmpty 那一支），整张名单照放即可（D 节实证）。
//
// **"靠纪律在三条协程结尾放锁"这条路走不通**（同轮提过，记下以免再想）：runFixed / runCycle /
// runSnake **全是死循环**（`while (true)` / `for (;;)`），函数结尾是**不可达代码**；真正的出口是
// 散在各分支里的六七处 `co_return`。要靠纪律就得在每一处 co_return 之前各写一遍。
//
// ── 早前那一版形状（基类 + 虚函数，用户后来指出"按普通函数理解是错的"）─────────────────
// 一个基类——构造函数试锁、一个虚函数装业务、析构函数收尾；业务协程体由子类覆写那个虚函数来写。骨架：
//     class LockedRun {
//     public:  LockedRun(QString holder, 名单);      // 造令牌 + 逐台 tryLock
//              ~LockedRun();                        // **两拍铁律**：先 coro_.reset() 停协程，再逐台 releaseLock
//              bool begin();                        // 锁上了才 new DeviceCoro(run())
//              void stop() { coro_.reset(); }       // 非虚够用
//     protected: virtual DeviceCoro run() = 0;      // 业务：子类写的**协程体**
//     private:  std::shared_ptr<DeviceLock> token_; std::unique_ptr<DeviceCoro> coro_; };
//
// **两条可行性已由探针 scratchpad/coroshape 实证（ALL PASSED），不必再猜**：
//   · **虚函数可以是协程**——协程性长在**函数体**上不在签名上；C++ 只禁构造 / 析构函数、main、
//     constexpr 与 C 式变参函数做协程，virtual 不在禁列。经**基类引用**调用、co_await / co_return
//     一应俱全、返回不可拷不可动的 DeviceCoro（靠保证省略）全部实测通过。用户曾疑此处，证伪了。
//   · **promise 能从宿主接管令牌**——成员协程的 promise 若有能收 `(隐式对象实参, 形参...)` 的
//     构造函数，编译器就用它。以 `requires requires(SelfT &s){ s.coroToken(); }` 鸭子类型钉扣 +
//     默认构造作退路，**机制层遂不必认识宿主类型**，现有五条协程也一字不改（落到退路）。
//
// **这个形状把 2026-09-02 否决案的两条致命理由结构性地解掉了**（故不是把旧提案请回来，是前提变了）：
//   · "无锁挂起将不可打断"——基类只在**锁上之后**才 `begin()`，"有锁"成了协程存在的前提；
//   · "裸跑协程的可打断性降级为纪律"——用户已裁定不再有裸跑协程（所有锁都是强锁）。
// 连带：强份额搬到基类 ⇒ final_suspend 的 reset 不再杀令牌 ⇒ 放锁改为基类析构显式做 ⇒
// **归还回执簿（DeviceLock::enroll）整个可删**——它的存在理由就是"没人显式放"。
//
// **三处要留神（真代价，别在动手时才发现）**：
//   · **构造函数报不了败**。今天是协程体自己 co_return false 并各记各的人话（"云台 / 采集卡 已被
//     占用或未连接" / "设备已被占用或未连接"），改后要么基类统一一句（丢型号语境），要么再添一个
//     "报败话术"的虚口（又多一个虚函数）。
//   · **~LockedRun 的两拍顺序是铁律**：先停协程、再放锁。反了就是"锁已放而协程还在跑"——那一瞬
//     别人抢得到锁，而旧协程手里还攥着设备。
//   · **AcqTask 三条协程别拆成三个子类**（它们共用 prepareAll / acquireAll / deliver）：
//     一个子类 + 一个 shape 字段，run() 里分派。
//
// ── 早前勘察的另外三条路（留档，结论已被上面的模板方法形取代）──────────────────────
// **勘察过三条路，两条撞墙、一条可行**：
//  ① **子协程形**（模板是外层协程，业务是内层 `co_await body()`）——**撞的是老墙**：一帧一令牌，
//     内层 promise 自造的令牌过不了外层设备的 lockMatches（见 AcqTask.h 与本文件的否决案）。
//     要通就得让内层 promise **继承**外层令牌（`promise_type` 可由协程实参构造，技术上做得到），
//     但那样内外两帧会抢同一支铃（每次挂起都 arm），等于把"一帧一令牌"换成"一铃两主"。不值。
//  ② **promise 接管**（把设备名单做成协程的**第一个实参**，`promise_type` 的构造函数照样收得到：
//     序幕在 promise ctor 里试锁，收尾在 `~promise_type` 里逐台 `releaseLock`）——技术上成立，
//     而且**收尾落在 promise 的析构里比落在 final_suspend 里更硬**（挂起中 destroy 也照跑），
//     归还回执簿可以整个删掉。代价：协程签名被锁请求绑架，且 promise 要认识 `DeviceBase` 名单
//     ——机制层最内的那一圈从此认识设备清单，分层上是退步。
//  ③ **同帧 RAII**（不是函数模板而是一个类型）：`co_await` 交回的不再是裸令牌而是一枚"锁段"，
//     它的析构（局部量，必早于 final_suspend）做归还。**这条最省**：不引入第二帧、不动 promise、
//     调用点想漏都漏不掉（拿不到令牌就等于没拿到锁段）。代价是 `DataT` 要可默认构造 + 可移动赋值
//     （`AwaiterBase` 的约定），而"移动过的锁段不得重复归还"得靠份额语义兜（回执做成 shared 即可）。
//
// （②"promise 接管"当时被我记为"分层退步，机制层最内圈要认识设备名单"——**在模板方法形下不成立**，
//  名单住编排层的基类，promise 只认识"一枚外来令牌"，一个 DeviceBase 都不认识。那条反对撤回。）
//
// **今天不做，理由是收益小于扰动**：序幕省下的是五处各五行，而收尾今天已经由回执**结构性**保证了
// ——模板方法只是把它从"令牌析构"挪到"看得见的一行"，正确性不增。
// 另记用户的判断：锁 / 等待器 / 协程帧 / 协程体这四者的配合**消不掉**（从前试过划清界限，结果是
// 踩踏）；模板方法只能把那份纪律收到一处，不能让它消失。
// ============================================================
