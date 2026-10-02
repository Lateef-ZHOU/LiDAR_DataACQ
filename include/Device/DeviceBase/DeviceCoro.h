#pragma once
#include <algorithm> // ranges::all_of（判齐谓词）
#include <concepts>  // derived_from（收集器族的钉扣）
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
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器两家 + 一口 HeldLock。
// 把设备栈的寿命形状 API 翻译成 `co_await RunAwaiter{...}` 一行（单台，或同族任意型号名单）；面向
// 调用方，对编排零认知——任务对象 AcqTask 与设备页的测试协程都是它的消费者。
// 等待器只管**一次**等待，交出的果一律"出生态即没成"（`AwaiterBase<DataT>` 对 DataT 的唯一
// 约定）：HeldLock 交**本帧持有的锁**（空 = 没锁上）、Sleep 交 bool、Run 交回那批单据（空名单
// = 没成）。run 的可靠性是 Device 内政（看门狗换斗重发，超时不出协程）——协程循环只为多帧 /
// 业务节拍，不为重试。
//
// 四方分工（关键：谁触发 resume 的对象必须活得比 resume 久）：
//   · 等待器（co_await 临时量）——写一个 onSuspend 钩子即成；Sleep 自带表，Run 把表 / 重试 /
//     撤除全托 Device，撤单归自己的析构；
//   · 组合（AwaiterBase::Cell，shared 私有子对象）——只装"必须活过等待器"的两样：采集数据与
//     续体。交出去的一律是弱观测的可调物：等待器亡即组合亡、promote 打空，**寿命安全是形式
//     属性**，不靠"促调只发生在挂起期间"的论证；
//   · promise——准备模块 / 后处理模块（试锁 / 放锁），持本帧的锁令牌 lock_（身份 + 取消铃）；
//   · DeviceCoro——纯协程寿命持有者（eager 启动 + 析构唯一拆帧 + done）。
// ============================================================
// ── LockRequest：一次 run 的**锁请求**——占用者名字 + 要锁哪几台。
//    **它是协程的第一个形参**，而 promise 正是照它建起来的（见 promise_type 的构造函数）。
//    名单收 vector 而非变参：促成 promise 构造的是协程的形参列表，那里只能是一个具体类型。
struct LockRequest
{
    QString holder;                                       // 占用者名字（只作显示：合集栏 / 设备页现问）
    std::vector<std::reference_wrapper<DeviceBase>> devs; // 要锁的名单（读作引用，底下是指针）
};

class DeviceCoro
{
public:
    struct promise_type
    {
        // ══ 准备模块 / 后处理模块（用户定）══════════════════════════════
        // 要的本质是**两件通用模块**：一个能启动协程的准备模块、一个协程结束时调用的后处理模块。
        // 顺序执行下三次顺序调用天然成立；协程下被击穿，因为**协程函数返回不代表协程结束**。
        // **落点就是本类**：构造函数 = 准备模块（试锁），析构函数 / final_suspend = 后处理模块（放锁）。
        // 于是**协程体里既没有序幕也没有收尾**，只剩业务。
        // ⚠ 靠纪律在协程体结尾放锁走不通：编排协程多是死循环，函数结尾是不可达代码，真正的出口是
        // 散在各分支里的多处 `co_return`。
        //
        // **promise 收得到协程的实参**：标准 [dcl.fct.def.coroutine] —— promise 若有能接收**协程形参
        // 列表**的构造函数，编译器就用它，否则才退回默认构造；成员协程还把**隐式对象实参**排在最前。
        // 次序（实测）：promise ctor → initial_suspend → 协程体首句。
        // 协程帧够不着函数体里的局部变量，所以东西只能从**签名**进——而签名这条路是开的。
        //
        // 三支构造：成员协程（隐式对象实参打头）、非成员协程（锁请求打头）、不加锁的协程（默认）。
        // 互不二义：第一支要 ≥2 个实参且第二个是锁请求，第二支要第一个就是锁请求。
        template <typename SelfT, typename... RestT>
        promise_type(SelfT &, const LockRequest &request, RestT &&...) { engage(request); }
        template <typename... RestT>
        explicit promise_type(const LockRequest &request, RestT &&...) { engage(request); }
        promise_type() = default; // 不带锁请求的协程：没有令牌、名单为空（locked() 恒假）

        // 后处理模块的**最全那一层**：帧亡即跑，连"挂起中被 destroy"也覆盖到
        // （那条路不经 final_suspend）。放锁幂等且验锁，故与 final_suspend 里那次重复无害。
        ~promise_type() { releaseAll(); }

        // 态①（两扇赋值门 delete ⇒ 允许特需析构）：promise 由编译器就地构造，从不拷贝搬家。
        promise_type(const promise_type &) = delete;
        promise_type &operator=(const promise_type &) = delete;
        promise_type &operator=(promise_type &&) = delete;

        // **本帧持有的锁**（空 = 没锁上）：协程体经 `co_await HeldLock{}` 取用。
        // **它就是 `lock_` 本尊**：锁在不在不另设一个 bool——令牌自己就是那个事实。
        // **交非 const 份额**：等待器要 arm 得了那支铃——`arm` 非 const，交 const 就换不了弹。
        // **const 那道守卫画在帧的边界上**：帧内（promise / 等待器 / 协程体）持
        // `shared_ptr<DeviceLock>`，**设备侧一律 `shared_ptr<const DeviceLock>`**（口子签名如此，
        // 调用点隐式转换）——「换弹权止于协程帧」，设备劫持不了取消铃。
        [[nodiscard]] const std::shared_ptr<DeviceLock> &held() const noexcept { return lock_; }

        // 锁请求成没成（持有者在 `new DeviceCoro(...)` 之后立刻问得到，不必等协程体）。
        [[nodiscard]] bool locked() const noexcept { return bool(lock_); }

    private:
        // 准备模块的身子：**造令牌 → 逐台试锁 → 成了才落槽**。
        // **没锁上就不落槽**，于是“`lock_` 非空 ⟺ 本帧持锁”是个结构事实，不靠第二本账。
        // 半途失败当场收干净（已锁上的那几台），而不是拖到后处理模块——因为那时 `lock_` 是空的、
        // 出示不出凭据。这是"锁本身即账本"的必然代价。
        void engage(const LockRequest &request)
        {
            devs_ = request.devs;
            auto token = std::make_shared<DeviceLock>();
            for (DeviceBase &d : devs_)
                if (!d.tryLock(token, request.holder))
                {
                    for (DeviceBase &done : devs_)
                        done.releaseLock(token); // 收干净：没锁上的那台是空动作
                    return;                      // 不落槽 ⇒ locked() 为假
                }
            lock_ = std::move(token); // 全员锁上了才置位
        }

        // 后处理模块的身子：**先复位再解锁**。
        //   · 先复位：摘出即防重入，且“放过了没有”这件事也由 `lock_` 自己记着（空 = 放过了）；
        //   · 再解锁：整张名单照放。**幂等 + 验锁**是这里的承重——期间已被别人锁上的那台
        //     凭据不符，被 lockMatches 当场挡下（不动别人的锁）。
        void releaseAll() noexcept
        {
            const auto token = std::exchange(lock_, {});
            if (!token)
                return;
            for (DeviceBase &d : devs_)
                d.releaseLock(token);
        }

        std::vector<std::reference_wrapper<DeviceBase>> devs_; // 本帧请求锁哪几台（准备模块填）

    public:
        // 锁令牌：**与锁同生同灭**（身份 + 取消槽两件一体，见 DeviceLock）。
        //   · 身份：指针本身即 identity——设备 lockMatches 比对的就是它；
        //   · 取消入口：调它 = 摇槽里那支铃 = 打断当前挂起的那次等待；
        //   · **换弹权止于协程帧**：帧内（本 promise / 等待器 / 协程体）持非 const 份额，
        //     **设备侧一律 `shared_ptr<const DeviceLock>`**——设备只调得动 ring，劫持不了取消铃；
        //   · 唯一置位点 = 准备模块（全员锁上才落槽）；唯一复位点 = 后处理模块。[仅主]
        //
        // **令牌锁上了才造**："`lock_` 非空 ⟺ 本帧持锁"是结构事实，不另设 bool（一个事实一处）。
        // 前提（用户定）：要协程参与的任务**一律加锁并占用设备**，不加锁的"裸跑协程"零客户。
        // **代价明码**：没锁上的协程若竟然挂起，那一次等待没人打断得了（`await_suspend` 的 arm 处
        // 已判空，不会崩）——按约定那种协程第一件事就是 co_return。
        //
        // **锁的寿命不绑在协程帧上**（设备槽里也持着强份额）。规矩是：**协程自己负责——它死的
        // 时候必须把自己停掉**，那一句就写在下面的 ~DeviceCoro 里。这个保证要**锁、等待器、协程帧、
        // 协程体**四者配合（协程体必须在等待器交回"没成"时 co_return）；这层耦合消不掉（用户定：
        // 给四者划清界限的做法试过，结果是踩踏），故不补。
        std::shared_ptr<DeviceLock> lock_; // 空 ⟺ 本帧没持锁

        // 仅协程机器调用（标准保证至多一次，序于 initial_suspend 之前）；铸出的是唯一
        // 拥有者（~DeviceCoro 拆帧）。body 是 complete-class 上下文，可直接按值返回。
        DeviceCoro get_return_object()
        {
            return DeviceCoro{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; } // eager：调用即跑试锁

        // 一切完成路径的必经点（正常 co_return / 取消恢复后 co_return / 异常吞掉 / 试锁
        // 失败早退），且晚于体内局部量析构——**放锁点**。
        // **绕过路径（挂起中 destroy）由析构函数覆盖**：那条路不经本口，而 `~promise_type`
        // 照跑——这正是把后处理模块写在析构里（而不只写在这儿）的理由。
        std::suspend_always final_suspend() noexcept
        {
            // **后处理模块**：done 帧会滞留在持有者的槽里（AcqTask 的 coro_ 到下次开始才换），
            // 锁不能跟着滞留——故放锁不能只写在析构里。
            // 复位由 releaseAll 自己先做（取消入口随之同灭），这里不再另写一句 reset。
            releaseAll();
            return {};
        }
        void return_value(bool) noexcept {}    // 锁的释放不在此——后处理模块全路径覆盖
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
            // 按值拷一份（不可取引用）：本次促调会把协程一路跑到 final_suspend，那里的
            // releaseAll 会把 promise 的 lock_ 清空——份额持过整个调用，才不会在自己体内被析构。
            // 空 = 已收尾（后处理模块复位过）或本帧压根没锁上——两种都无铃可摇，静默即正解。
            if (const auto lock = h_.promise().lock_)
                lock->ring(); // ① 优雅退出（收掉当前挂起的等待）
        h_.destroy();      // ② 释放帧
    }

    // 帧已结束（co_return 后停在 final_suspend）。"槽空闲"的另一半（判空）归包装持有者。
    [[nodiscard]] bool done() const { return h_.done(); }

    // **锁请求成没成**：准备模块在协程体第一条语句之前就试完了，故持有者 `new DeviceCoro(...)`
    // 之后当场问得出，不必等协程体也不必另设回调。没带锁请求的协程恒为假（它没有令牌）。
    [[nodiscard]] bool locked() const { return h_.promise().locked(); }

private:
    const std::coroutine_handle<promise_type> h_; // 构造即持活帧，终身不换手
};

// ── **真等待器两家**（SleepAwaiter / RunAwaiter）同出一门（AwaiterBase），各写一个
//    onSuspend 钩子即成。共同形状（约定）：
//    · await_ready 恒 false——完成通道唯一，"本就无等待"走 await_suspend 返 false 支；
//    · one-shot 门 = 组合里的续体槽（exchange 仲裁）：谁先夺到谁恢复，后到打空静默；
//    · 到点路必存在、挂起不永眠：Sleep 成员表；Run 靠 Device 看门狗（周期重试，不促醒）+
//      三出口（交付 / 用户停 / 断联级联），不冻结；
//    · 结局编码：出生态 = 没成（Sleep 出生 false；Run 出生空名单——拒收即此），恢复
//      路写终值；被打断时交的正是"没成"；
//    · 交出去的可调物只弱观测组合（不认等待器）：promote 成即证组合活、promote 空即静默作废；
//      促发后组合由该强份额续命，故"resume 之后碰它"不再是 UAF；Device 侧迟到投递另有交换门；
//    · 拷贝 / 赋值 delete（co_await 全表达式临时量，不可搬运；const 强份额成员自动焊死赋值门）。
// **只写钩子**：挂起定式（持组合 + co_await 三口 + 置续体时机 + 登记取消铃）全收进 AwaiterBase
// ——新增一种等待 = 写一个类、一个 onSuspend。
// **`HeldLock` 不在其列**：它**从来不等**——不需要组合、不需要 Resumer、也没有取消铃要登记，
// 只有"从帧里读一个值"这一件事（见其类注）。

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
    //    器、也不必认识本类**——收一个 std::function 就够，组合的类型全程不外露。
    //    **结局的类型即 DataT**：两家等待器要带回的东西各不相同——定时交 bool、一批 run 交那批
    //    单据；参数化一次，派生类不必遮蔽 await_resume。
    //    **DataT 的唯一约定：默认构造 = 没成。** 出生态即它，取消铃亦是它（`resume(DataT{})`）
    //    ——false / 空名单都天然满足，故"两条败路"不必各写一份开门代码。
    using Resumer = std::function<void(DataT)>;

    AwaiterBase(const AwaiterBase &) = delete;

    // 完成通道唯一："本就无等待"走 await_suspend 返 false 支，不设 ready 捷径。
    bool await_ready() const noexcept { return false; }

    bool await_suspend(const std::coroutine_handle<DeviceCoro::promise_type> h)
    {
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
        // 钩子只拿一样：Resumer。令牌不经钩子下发——它由派生类在**自己的构造函数**里收下、
        // 存进基类的 `lock_`，本口与派生类共用那一份。
        if (!onSuspend(resume))
            return false; // 不挂起（拒收 / 空名单）：门未开、槽已空，钩子里的同步提交只落数据

        cell_->h = h; // 置续体：派生类的钩子签名里没有 coroutine_handle，遂无从外泄
        // **挂起成立之后**才登记取消铃——而"取消"无非就是**交一个'没成'再促发**，那正是
        // Resumer 本身的语义，故铃 = `resume(DataT{})` 一句，不必再手写一份开门代码
        // （DataT{} = 没成，是本类对 DataT 的唯一约定）。若已有人交过好结果，交换门早已关上，
        // 迟到的 `resume(DataT{})` 撞上空门即静默。
        // 收尾也不必管——**谁发出去的东西谁在自己析构里收**（见 ~RunAwaiter：协程一恢复就走出
        // co_await 全表达式，而临时量的析构必早于下一条语句，故设备停机必先于协程的下一步）。
        // 铃自足：只捕一份 Resumer（其内只弱观测组合），不碰等待器、不碰协程帧。
        // `lock_` 空 = 本帧没锁上（令牌与锁同生，见 promise_type）。按约定那种协程第一件事就是
        // co_return，到不了这里；真到了也只是这一次等待没人打断得了，而不是空指针解引用。
        if (lock_)
            lock_->arm([resume] { resume(DataT{}); });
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
    // **令牌从构造函数进来**（用户定），不从 promise 里捞：协程体先 `co_await HeldLock{}` 拿到
    // 本帧的锁，再原样交给每个等待器。
    // 收益是**依赖显式**：一个等待器出示的是哪一枚锁，写在它的构造点上，不是"从所在的帧里
    // 隐式捞一枚"。连带：本类 `await_suspend` **一次都不碰 promise_type**，只用它收下的 handle
    // 去置续体——"问本帧锁上了没"那唯一一件要 promise 的事，收在 HeldLock 一处（见其类注）。
    // **代价明码**：每个 co_await 站点多一个实参，传空即那一次等待不可打断（且不报错）。
    explicit AwaiterBase(std::shared_ptr<DeviceLock> lock) noexcept : lock_(std::move(lock)) {}
    ~AwaiterBase() = default; // 从不经基类销毁（等待器恒以具体型析构）——非虚 + protected 封死裸删门

    // 本帧令牌：派生类出示给设备验身份（下单 / 撤单），本类拿它登记取消铃。
    // **protected + const**，合"protected 只放 const 数据"；const 成员顺带焊死两扇赋值门。
    const std::shared_ptr<DeviceLock> lock_;

private:
    // 挂起钩子（**私有纯虚**，NVI：可变点全私有虚，公开面只 co_await 三口）：递交 / 起表 /
    // 挂自家的铃；返 false = 不挂起。只给 Resumer——令牌派生类自己就有（基类的 `lock_`），
    // promise 更不外递（那会把 final_suspend / 帧本身一并交出去，最小权限不成立）。
    virtual bool onSuspend(const Resumer &resume) = 0;

    // 唯一强份额：本器一死组合即亡，外挂诸铃的 weak 当场过期。
    // **`SoleOwner` 而非裸 `shared_ptr`**：`const` 只焊死改指向、拦不住 `auto keep = cell_;`；
    // SoleOwner 拷贝 / 赋值 / 搬家四门皆封，对外只出 weak——"组合活不过本器"是类型说了算
    // （见 SoleOwner.h）。
    const SoleOwner<Cell> cell_;
};

// ============================================================
// HeldLock —— 把**本帧持有的锁**交回协程体。协程体首行：
//   `const auto lock = co_await HeldLock{};`
//   `if (!lock) co_return false;`             ← 空令牌 = 没锁上（结局即载荷，不另设 bool）
// 拿到的那一枚此后要**逐个交给其它等待器的构造函数**（见 AwaiterBase），并出示给直呼口
// （`prepare` / `consume` / `sendParams` / `setMounting`）验锁。
//
// **它不试锁**：试锁由 **promise 的构造函数**（准备模块）在协程体第一条语句之前做完，放锁由
// 析构函数 / final_suspend（后处理模块）做。
//
// **它不是 AwaiterBase 的子类**：它**从来不等**——既不需要组合（Cell）、不需要 Resumer、也没有
// 取消铃要登记，只有"从帧里读一个值"这一件事。五行，且每次 co_await 不必分配组合。
//
// **全栈只有它碰 promise_type**："本帧锁上了没有"这件事只有帧自己知道，
// 而 `await_suspend` 收的就是 handle——那是协程给等待器的标准通道。收在一处即可。
// ============================================================
class HeldLock final
{
public:
    // 完成通道唯一：恒 false + await_suspend 返 false（= 不挂起，紧接着取果），与两家真等待器同形。
    [[nodiscard]] bool await_ready() const noexcept { return false; }

    bool await_suspend(const std::coroutine_handle<DeviceCoro::promise_type> h) noexcept
    {
        lock_ = h.promise().held();
        return false; // 不挂起
    }

    [[nodiscard]] std::shared_ptr<DeviceLock> await_resume() const noexcept { return lock_; }

private:
    std::shared_ptr<DeviceLock> lock_; // 出生态空 = 没锁上（与等待器的"出生态即没成"同调）
};

// ============================================================
// SleepAwaiter — 协程定时等待（可打断）：单发 QTimer 成员即表（器亡表亡，绝无迟到 fire）。
// 采集数据 = 一枚 bool（**睡满了没有**），无账可攒：到点铃只是"调一次 Resumer"交 true；
// **取消路一行不写**——出生态就是 false，被打断时基类直接开门恢复，协程读到的自然是"没睡满"。
// 两条路谁先夺到门谁恢复；二值即全集（无人交付、恒挂起成），故不设枚举——与 HeldLock 同调：
// **co_await 一个等待器得到的 falsy 就是"没成"**。
// ms ≤ 0 照样挂起（起 0 表，下一轮事件循环即到点 = 让一轮）。
// 后到的那支铃仍会写一次结局，但那发生在协程已恢复之后（await_resume 在 resume 内同步取完值），
// 观察不到——故不为它另设仲裁位。
// ============================================================
class SleepAwaiter final : public AwaiterBase<bool>
{
public:
    // 令牌交给基类（登记取消铃用）；本器自己用不着它——睡觉不找设备。
    SleepAwaiter(std::shared_ptr<DeviceLock> lock, const int ms) : AwaiterBase(std::move(lock)), ms_(ms)
    {
        timer_.setSingleShot(true);
    }

private:
    bool onSuspend(const Resumer &resume) override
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
// **斗那一格只有一个**：下单时装原型，判齐后被成品顶替。不设 `{proto, result}` 两格同型——
// **两个同型字段用位置编码一个状态**正是要避免的东西；"我是原型还是成品"由**斗自己答**
// （`Collector::settled()`）：一只斗既是参数又是结果，那个区分本就该长在它身上。
// **原型的信息不会丢**：`makeSelf` 把 const 指示区照抄进新斗，故成品里本就带着"我下的什么单"
// （云台的目标位形就在斗的 `target()` 上）。
//
// **两格都得是值 / 份额，不能是引用**：`RunAwaiter{lock, daq, daq.acquire(sec)}` 里那支份额是
// **临时量**，若斗那格写成 `const 族斗 &`，全表达式一结束就悬空。设备那格是引用则安全——设备由
// 装配根值持有，活得比任何一次 run 长。
//
// **结果住在单据里**：`orders_` 由等待器独持强份额、诸铃弱观测（见 RunAwaiter），迟到的铃
// promote 不到就作废，不会往已释放内存写。**换来的是一件真东西**：设备与它的结果在返回值里
// **成对**，多卡同采时 `for (auto &o : r) o.dev.consume(lock, o.collector, …)`，不必靠"下标与
// 下单顺序对应"这种人的约定。
template <typename FamilyT>
struct RunOrder
{
    using ColT = typename FamilyT::CollectorBase;

    FamilyT &dev;                          // 交给哪台（族基引用；装配根值持有，寿命必长于本次 run）
    std::shared_ptr<const ColT> collector; // 下单时是原型，判齐后是成品（`settled()` 分辨两者）
};

// ── 一批 run 的账本就是**那本单据**，不另立第二个类型。
//    **空 ⟺ 没成**：铃只在全满时把整本交出去，其余每条路（本单空份额 / 拒收 / 取消 / 空名单）
//    交的都是 `{}`。调用面遂是 `if (r.empty()) co_return false;`——与 HeldLock 的 `!lock` 同形：
//    **结局即载荷，用载荷自己的空态表达没成，不另设一份账**。"全格皆满才算成"那一判只发生
//    一次，且发生在它本来就发生的地方（铃逐格记账后判齐）。
//    取材归使用端：云台斗直接读 `measured()`；采集卡斗原样递给族口 `consume`（族层在那里转到
//    具体型）。
//    **单据就是账本**：铃弱观测的、写的、扫的、交的是同一个对象——少一个概念、少一次分配，
//    且设备与它的结果在返回值里天然成对。

// ============================================================
// RunAwaiter<FamilyT> — 一批 run 的等待器：**下单 + 攒账 + 判齐 + 撤单**四件都在这儿。
//   if ((co_await RunAwaiter{lock, gmb, gmb.collectorFor(g)}).empty()) co_return false; // 单台
//   const auto r = co_await RunAwaiter<DAQDeviceBase>{lock, {{a, a.acquire(sec)},       // 多卡同采 join
//                                                            {b, b.acquire(sec)}}};
//
// **按族模板化**：`FamilyT` 是族基（GMBDeviceBase / DAQDeviceBase），账本元素型由
// `FamilyT::CollectorBase` 给出。**批量天然族内同质**（一台云台带多张卡同时开采），族基本身就是
// 可存的类型，故单据是**数据**（设备引用 + 斗份额），"启动"就是族口 `begin` 的一次虚调用。
// 混族同批不可能——那是这笔交易付出去的东西，而它零客户。
//
// **单据即账本，且只此一员**：`orders_` 本器独持强份额、诸铃只弱观测。下单在 onSuspend、记账
// 在铃、撤单在析构、交付在 await_resume——四件事同一个对象，**且设备与它的结果同住一格**。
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
    // 引进来才写得出 onSuspend 的签名。同门的 SleepAwaiter 基类不带依赖参数，无此手续。
    using Base = AwaiterBase<Orders>;
    using typename Base::Resumer;

    // 单台（最常见）：括号形，收设备引用 + 一只斗。
    RunAwaiter(std::shared_ptr<DeviceLock> lock, FamilyT &dev, std::shared_ptr<const ColT> proto)
        : RunAwaiter(std::move(lock), {Order{dev, std::move(proto)}})
    {
    }

    // 多台 join：花括号名单形，同族任意型号任意台数（型号已擦到族基，名单天然同质）。
    // **本器独持强份额、诸铃只弱观测**——那一跳 promote 同时答"等待器还在吗"与"账本在哪"。
    RunAwaiter(std::shared_ptr<DeviceLock> lock, std::initializer_list<Order> orders)
        : AwaiterBase<Orders>(std::move(lock)), orders_(orders)
    {
    }

    // 运行期名单形（多卡任务：卡数开始时才知道）。调用面用圆括号：
    // `co_await RunAwaiter<DAQDeviceBase>(lock, orders)`——花括号会先试 initializer_list 那一口。
    RunAwaiter(std::shared_ptr<DeviceLock> lock, Orders orders)
        : AwaiterBase<Orders>(std::move(lock)), orders_(std::move(orders))
    {
    }

    // 撤单 = **本器的政策所在**：诸单只管听令停机，"该不该停"由这里判——**判据是账**。
    // 有账必已收场（设备交付即自行拆机），无账则"可能还在跑、也可能早停了"，一律停一次。
    // 这是自觉的取舍：**热路径**（正常交付）一个 if 走完；**冷路径**多停一次的代价只是 Device
    // 再判一遍，而它幂等、验锁、防重入。用降低冷路径判断精度，换掉一个要处处同步的在跑标志位。
    // 停机走族口 `dev.stop(...)`（族基自己有停机口，不必经 `device()` 绕一手）。
    ~RunAwaiter()
    {
        for (const Order &o : *orders_)
            if (!o.collector->settled())    // 斗还没收齐 = 这一单没收场
                // `this->` 是必须的：本类是模板，非依赖名查不到依赖基类 AwaiterBase 的成员。
                o.dev.stop(this->lock_); // 令牌由本器出示（构造时收下，见 AwaiterBase）
    }

    // **await_resume 直接继承基类的**：本器的 co_await 值就是那批结果——**一支要么全满、要么空的
    // 名单**。下行的是原型，上行的是 `start` 照原型现造、worker 喂满的**另一只**（两只结构性地
    // 不是同一个，见 DeviceBase.h::start）。整条链——
    //   worker CAS 摘状态 → `st->done(st->collector)` → 本器的铃写第 i 格（**逐格增量**攒）
    //   → 攒齐了整本交进基类的 Cell → 协程恢复 → await_resume 取出。
    // `orders_` 与 Cell 各司其职：前者是**攒**的地方（本器强持、诸铃弱观测，可乱序填），
    // 后者是**交**的地方（一次性，随协程恢复取走）。二者不是两份账——攒的那本攒完即定，交的那
    // 份只被读一次。

private:
    // 判齐：**全格皆满才算这批成了**。提成具名静态的理由：
    // ① 铃里遂是四行，一行一件（判败 / 记账 / 判齐 / 促发）；
    // ② 它是**纯谓词**——不碰任何成员。`static` 把这一点变成编译器管的事，于是铃仍然一个成员
    //    都不捕（"铃不捕等待器"是本器寿命安全的根据，见类注）；
    // ③ 账本"满 ⟺ 这批成了"有唯一落点：`await_resume` 交出去的那支名单是空是满，与本口
    //    是同一条尺子。
    // **空名单在此不可达**（`onSuspend` 先挡了空名单 ⇒ 压根没有铃），故不为"空集恒真"另写
    //    特例；"没下单就谈不上成"那一判由账本恒空、调用面 `r.empty()` 承担。
    [[nodiscard]] static bool allSettled(const Orders &orders) noexcept
    {
        // 谓词要**两跳**（解份额、再问斗），故用 all_of + 一支 lambda。
        // 判空是防御：族口造的斗恒非空，而空原型会在 `begin` 处被拒收（返 false），那条路压根
        // 挂不起来，故此处到不了空。
        return std::ranges::all_of(orders, [](const Order &o)
                                   { return o.collector && o.collector->settled(); });
    }

    // 挂起钩子（基类 NVI 调用）：逐单启动，**全有全无**。返 false = 不挂起。
    bool onSuspend(const Resumer &resume) override
    {
        // 令牌是构造时交进来的（住基类的 `lock_`），本口与析构都直接用，不必再抄一份。
        if (orders_->empty())
            return false; // 空名单不挂起——否则无人可促，协程永挂（本行是结构性兜底）
        for (std::size_t i = 0; i < orders_->size(); ++i)
            // 本单的拉铃 = **判败 + 记账 + 判齐 + 促发**，四件都是编排层自己的事。
            // **空份额即当场判败**（全有全无）：一单没成，整批就没成，等齐余下诸单毫无意义。
            // 写成显式判败，而不倚赖"teardown 多半伴着摇取消铃、协程照样被唤醒"——哪天有一条
            // teardown 路径不摇铃，协程就会挂在那儿等一个永不到来的齐。
            // **不设在飞计数**：计数器要与"下单 / 结账"两处同步，而同步压力是白付的——名单是
            // 个位数（同时采集 2 台，10 台以内都该遍历），且计数器还会引入时序坑（若哪天设备在
            // start 内同步回铃，`--` 就跑在 `++` 前，计数变负、永远判不齐 = 协程永挂）。
            // 遍历对下单顺序、同步与否一概免疫。
            // **铃对账本弱持，且第一行就 promote**——这一跳同时回答两件事：等待器还在吗、账本
            // 在哪。二者本就是同一个对象的两个问法（账本是本器的成员），故**一次触碰即够**。
            // 早退的价值不是省那点开销，是**消掉"孤儿账本"这个状态**：账本若被诸铃强持，等待器
            // 死后它还活着，迟到的铃会把记账 + 判齐整套活干进一本没人会读的账。账本的寿命恰是
            // 等待器的寿命，写进去的每一笔都必有人读。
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
                            resume(*orders); // ④ 齐了：整本提交 + 恢复（此后每单的斗都是成品）
                        // **③④ 这两处 `*orders` 不是"代客解引用"**（看着像，故留证）：
                        //   · `allSettled` 是**对值的纯谓词**，不是资源的消费者。铁律禁的是传递端
                        //     替接收端判空，而本口根本没有判空的业务——真收一份份额，它就得回答
                        //     "账本不存在算什么"，而唯一答得出的是 false，那就把"没有账本"与"还没
                        //     齐"混成一个值，是第二本账。而这问题上面第 ⓪ 行已经答过一次。
                        //   · `resume` 若改收份额，`DataT` 就成了 `shared_ptr<Orders>`：**协程从此
                        //     共持账本**，账本活过等待器——`SoleOwner` 保住的"账本寿命恰是等待器
                        //     寿命"会从内部被击穿。外层份额是**寿命机制**、内层的值才是**交出去的
                        //     东西**，两者合并即失守（同 `shared_ptr<Order[]>` 那一问的形状）。
                        // 铁律留下的唯一边界是"调用端自身的业务判断"，第 ⓪ 行那一跳 promote 正是它。
                    },
                    this->lock_))
                return false; // 拒收：已启动者随本器析构撤单
        return true;          // 全员收下即挂起
    }

    // 诸单**即账本**：**本器独持强份额，诸铃只弱观测**（与基类的 Cell 同一形制，同一个
    // `SoleOwner`）。一次分配；出生态那一格斗全是原型 = 全没成。
    // **强持只在本器**是刻意的——账本的寿命遂恰是等待器的寿命，"迟到的铃写进一本没人读的账"
    // 这个状态结构性不存在（见 onSuspend 那一跳 promote 的注），由类型兜底。`Order` 有引用成员
    // 故不可赋值——本容器只构造、只遍历、只改斗那一格，不 assign 不 erase，够用。
    const SoleOwner<Orders> orders_;
};

// CTAD：`RunAwaiter{lock, gmb, gmb.collectorFor(t)}` 由第**二**实参定族（第三实参是非推导语境）。
// 名单形（`RunAwaiter<DAQDeviceBase>{lock, {{a, ...}, {b, ...}}}`）须显式写族——花括号里是 Order 的
// 聚合初始化，推不出来。
template <typename FamilyT>
RunAwaiter(std::shared_ptr<DeviceLock>, FamilyT &,
           std::shared_ptr<const typename FamilyT::CollectorBase>) -> RunAwaiter<FamilyT>;