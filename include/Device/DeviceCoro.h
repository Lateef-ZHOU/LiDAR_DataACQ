#pragma once
#include <coroutine>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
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
//   · 等待器（AwaiterBase 族，co_await 临时量，resume 期间即析构）—— 挂起骨架在族根定死
//     （存续体 → onStart 启动 → 成功才登记打断路径；take 摘续体即注销登记——**登记期 =
//     挂起存活期**，闭包捕等待器 this 类型安全 [二十九裁]）；单设备版把 shared<const MetaT>
//     （唯一事实源）与装进独苗 Resumer 的恢复器（捕 this 打 take：提交数据 + 恢复协程）
//     交给 Device::start，恢复时从交付槽取结果。
//   · promise（定制句柄，frame 寿命）—— run 域零参与（打断经盲调用闭包，不持 run 句柄
//     [2026-07-17]；**锁域收归** [三十裁用户改判："把注册的设备递交给 Coro，Coro 尝试加锁"]）：
//     持三件——**可变槽 finishAwait_**（族根启动成功后登记"怎么收掉当前等待"、take 注销）、
//     **取消入口独苗闭包 cancel_**（内容 = 摘槽调之；原 promise::cancel() 薄转发已合并入
//     闭包，锁收其 weak 份额 [十八裁]）、**锁务幕僚 locker_**（三十一裁复活、·修不识主公：
//     内持 per-run 锁 [NSDMI 出生自造、回调焊死] + 名单，acquire 试锁 / release 幂等放锁
//     ——final_suspend 早放防僵尸帧占设备、~Locker RAII 兜底猝死路径；引信归主公
//     ~promise 析构体先拆，放锁通知恒打空）。**这与
//     dispatch_ + run_ 同一套路**：const 闭包一次注册永不换手，只换它读的可变槽。打断两源
//     殊途同归 cancel_：手动 stop（持有者槽 reset() → ~DeviceCoro）+ **设备扔锁**
//     （锁 weak promote → cancel_——取消桥，见 DeviceBase 的 DeviceLock 注）。打断的 resume 由设备 finishRun 摘出
//     恢复器完成，promise 是 durable 的，故全程无"resume 必须最后一句"踩踏。
//
// DeviceCoro 本身退化为纯协程寿命持有者（eager 启动 + 析构唯一拆帧 + done——不可拷不可动，
// 空/换/停的槽语义外包给持有方的 unique_ptr 包装，停止 = slot.reset() [二十八裁]）。
// ============================================================
class DeviceCoro
{
public:
    // ─────────────────────────────────────────────────────────
    // Locker — promise 的**私人幕僚**（三十一裁复活；·修 [用户]："Locker 不需要知道
    // promise——完全受 promise_type 管理的类"）：**不识主公**——内持 per-run 锁与名单，
    // acquire/release 自足，方法体遂全在类内（无 promise 依赖，前置声明与类外落座一并免）。
    //   · acquire：登记名单（append——分批合法，release 放并集）+ 逐台 tryLock 短路；
    //   · release：逐台 releaseLock + 清名单（幂等——二次进来空名单零循环；**纯锁务**——
    //     引信是主公自己的东西，由 ~promise 析构体先拆 [见 promise 析构注]）。
    // 双释放点：final_suspend 手动 release（**早放**——逻辑块执行完即放，"不然僵尸协程占
    // 设备"[用户：done 帧滞留槽中期间零锁]）+ ~Locker RAII（**兜底**——"协程死时总能
    // Release"[用户]，含挂起中猝死路径，令牌 weak 过期的野蛮释放降为三线极限保底）。
    // 两态封门态①：手写析构 + 拷贝双删（lock_ const 另焊赋值门）。
    // ─────────────────────────────────────────────────────────
    class Locker
    {
    public:
        explicit Locker(DeviceLockPtr lock) noexcept : lock_(std::move(lock)) {}
        Locker(const Locker &) = delete;
        Locker &operator=(const Locker &) = delete;
        ~Locker() { release(); }

        // per-run 锁份额出借口（RunAwaiter 两钩的鉴权凭据——只读引用，不转所有权）。
        [[nodiscard]] const DeviceLockPtr &lock() const noexcept { return lock_; }

        // 试锁：登记全体（append）+ 逐台 tryLock（短路：先败即返 false，已锁部分留登记内
        // 待统一释放）。vector 而非变参（用户问核）：pack 过不了 onStart 虚关卡（虚函数不能
        // 是模板）、**成员化即单型化**（promise 全程序单具体型，装任意组合只能类型擦除——
        // DeviceBase* 即现成零开销擦除）、且锁务对静态类型零消费；变参只活在 TryLock 构造
        // 隐转那一瞬（静态类型最后的消费点）。附赠：运行期 N（MultiRun 配置项）+ 分批 append。
        bool acquire(const std::vector<DeviceBase *> &devs)
        {
            devs_.insert(devs_.end(), devs.begin(), devs.end());
            for (auto *d : devs)
                if (!d->tryLock(lock_))
                    return false;
            return true;
        }

        // 放锁（幂等）：releaseLock 谓词保未获/他占/断联全 no-op。
        void release() noexcept
        {
            for (auto *d : devs_)
                d->releaseLock(lock_);
            devs_.clear();
        }

    private:
        const DeviceLockPtr lock_;       // per-run 锁本体（promise NSDMI 出生自造、幕僚持有）
        std::vector<DeviceBase *> devs_; // 锁下名单 [仅主]（acquire 登记、release 清空）
    };

    struct promise_type
    {
        // finishAwait_：**可变槽**（原名 cancelFn_——二十六裁随撞名清理正名："收掉当前挂起的
        // 等待"）——由 AwaiterBase::await_suspend 在**启动成功后**统一登记 [this]{ onCanceled(); }
        // （二十九裁族根收口：打断路径经私有虚打回具体等待器；**盲调用**：本 promise 不知道
        // 对面是什么，只管调）。**登记期 = 挂起存活期**：AwaiterBase::take() 摘续体即
        // exitAwait() 注销——本槽非空 ⟺ 某等待器正挂起存活 ⇒ 闭包捕等待器 this 类型安全
        // （原"值捕设备指针续命"与"陈旧闭包打空 no-op"两条结构性辩护随之退役）。本槽即
        // DeviceBase 公开纯虚 stop() 消亡的直接原因（类型擦除发生在闭包边界，共同基类不必背
        // 虚口）。**十八裁盘查判免（不独苗化）**：从不被拷贝（enterAwait 移入、cancel_
        // exchange 移出，全程独份）；真 one-shot 态在族根续体槽与设备槽 run_ 里、不在本槽。[仅主]。
        std::function<void()> finishAwait_;

        // cancel_：**取消入口 = 独苗闭包本体**（二十六裁：原 promise::cancel() 薄转发合并入此
        // ——"直接把 cancel 写成 lambda，其余调用者直接调 lambda 版本"[用户]；原名
        // onLockReleased_ 随之退休——它早已不只伺候锁：手动 stop 与设备扔锁殊途同归打这里）。
        // 内容 = 摘 finishAwait_ 槽调之。**exchange 即"检测 + 摘取"一体**（返回旧值，空即不调
        // ——空槽二次触发打空 no-op，结构不重入 [final_suspend 释放锁那次通知正是打空的那一发]）；本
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

        // locker_：锁务幕僚（三十一裁；·修——幕僚不识主公，**锁本体随之入幕**）：per-run 锁
        // 在此 NSDMI **出生自造、回调焊死**（创建权仍在 promise——表达式住本类定义内，幕僚
        // 只是持有人；二十六裁"为何不直接让 DeviceCoro 自己创建 Lock"谱系延续，原 lock_ 成员
        // 并入）。锁不出借（三十裁）：等待器经 p.locker_.lock() 取凭据、TryLock 经
        // p.locker_.acquire() 递名单；强引用 = 幕僚单持，寿命 = 协程帧——**一帧一锁即
        // per-run**。**声明必须末位**：析构最先——放锁通知经锁的 weak 打 cancel_ 时其须
        // 存活（引信已由 ~promise 析构体先拆）。
        Locker locker_{std::make_shared<DeviceLock>(cancel_)};

        // 返回类型即 DeviceCoro 本身（协程惯用法）：编译器在此自动找到 promise_type，无需
        // coroutine_traits 特化（那东西只能写在命名空间作用域，搬不进类，是段“魔法”）。
        // body 是 complete-class 上下文，DeviceCoro 在此视为完整，可直接按值返回、inline。
        // 调用次数核账（二十八裁后追问）：**仅协程机器调用，标准保证至多一次**（[dcl.fct.def.
        // coroutine] 序于 initial_suspend 之前——帧出生铸返回对象；get_ 名义是取，实为一次性
        // "铸造"钩子）。铸出的是**唯一拥有者**（~DeviceCoro 拆帧）——若真有第二次（须蓄意
        // 经句柄摸 promise 手调），即双主共帧、析构双杀，与拷贝同罪级。故安全**不靠**"多
        // 对象状态同步"（拥有型句柄无此说），靠语言的一次性契约 + 拷贝门已删。
        DeviceCoro get_return_object()
        {
            return DeviceCoro{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; } // eager：调用即跑试锁

        // final_suspend = **一切完成路径的必经点**（正常 co_return / 取消恢复后 co_return /
        // 异常吞掉 / 试锁失败早退），且晚于体内局部量析构、早于帧滞留——**锁的文明释放钩子**
        // （三十裁：用户问"能否从 promise_type 找到释放锁的钩子"——就是本口，原 ~Locker 的
        // 时点由此接任；releaseLock 谓词保证未获/他占/已断联全 no-op；释放触发的锁通知摘到
        // 空登记即静默 [登记期不变量：此刻必无挂起]）。
        // **必经性核账（三十裁·补 [用户质询"运行期间直接 h_.destroy() 呢"]）**：语言只保证
        // 完成路径走到本口——挂起中 destroy 帧会绕过（只析构在场局部量与 promise）。三十一裁
        // 后该路径由析构链接管：~promise 析构体拆引信 → ~locker_ RAII 放锁——**猝死路径亦
        // 文明释放**；令牌 weak 过期的野蛮释放（lockMatches 把 expired 当空闲）降为三线
        // 极限保底。真正禁"挂起中 destroy"的仍是设备槽恢复器悬垂（run 机器的账，见
        // ~DeviceCoro 顺序铁律）——本框架无此门：h_ 私有 const、全栈唯一 destroy 站点前置
        // cancel，**destroy 只发生在 done 帧上**是机制事实而非纪律。suspend_always 留住帧，
        // DeviceCoro 负责 destroy。
        std::suspend_always final_suspend() noexcept
        {
            locker_.release(); // 早放（幂等——~locker_ 兜底那次摘到空名单零动作）
            return {};
        }
        void return_value(bool) noexcept {}    // 锁的释放不在此——final_suspend 全路径覆盖
        void unhandled_exception() noexcept {} // 协程体不抛；兜底吞掉（出口仍经 final_suspend）

        // （试锁/放锁全权在幕僚 locker_——TryLock 递名单打 p.locker_.acquire()，协程侧无
        //   手动释放口：早放在 final_suspend、兜底在 ~promise 的幕僚 RAII。）

        // 记/销"当前挂起的收尾动作"对称口（原 enterAwait(DeviceBase*) 的继任：句柄换成盲调用
        // 闭包，promise 遂对设备零认知；exitAwait 随二十九裁新增——AwaiterBase::take 摘续体时
        // 注销登记，"登记期 = 挂起存活期"不变量的另一半）。
        void enterAwait(std::function<void()> fn) noexcept { finishAwait_ = std::move(fn); }
        void exitAwait() noexcept { finishAwait_ = nullptr; }

        // 拆引信（三十一裁·修——引信是主公自己的东西，幕僚不摸）：析构体先于成员析构运行，
        // 赶在 ~locker_ 放锁（→ 通知链 → cancel_ → 摘本槽）之前掐掉登记闭包。唯一非空场景 =
        // 挂起中帧毁（本框架无门的路径——登记闭包捕的等待器已亡，打响即 UB）；完成路径上
        // 登记本空，no-op。
        ~promise_type() { exitAwait(); }

        // （原 promise::cancel() 已随二十六裁合并进 cancel_ 闭包——薄转发不留；原
        //   lockCallback() 出借口随锁创建权移交 promise 消亡——先由 SelfLock 直取 lock_，
        //   后随三十裁锁不再出借，SelfLock 亦亡于 TryLock。）
    };

    // 句柄持有者：**不可拷贝、不可移动——五件特殊成员只手写一件（析构）**（二十八裁"避免
    // 函数出错的最好办法就是不写这个函数"[用户]：写析构出 bug 概率 p，五件全写 1-(1-p)^5
    // 奔 1 去。两态封门纪律回填自身：二十七裁的手写 swap 赋值随之退役——拷构拷赋显式删，
    // 移动两件因用户声明拷贝而不再生成）。
    // **构造即持活帧**（h_ const、无默认构造、无空态）：空/换/停的"槽语义"整体外包给持有
    // 方的 `std::unique_ptr<DeviceCoro>` 包装——
    //   启动 `slot.reset(new DeviceCoro(runXxx()))`：同类型 prvalue 进 new 表达式直构堆
    //     对象（C++17 保证省略，**不经移动**；make_unique 走转发必索 move 故不可用，裸
    //     new 是刻意的）；reset 先存新后删旧，旧帧收尾期间槽里已是新值；
    //   停止 `slot.reset()`：~DeviceCoro 优雅退出 + 拆帧——停止协程即释放 promise 不变；
    //   空闲判定 `!slot || slot->done()`——判空归消费端（代客解引用禁令）。
    // 协程签名不动（runXxx 仍返回 DeviceCoro）——包装留在调用侧，**零 coroutine_traits
    // 特化 / 零转换函数**（先前"协程直接返回智能指针"方案的弃因正是那段命名空间魔法；
    // optional 亦免特化，但其 emplace 转发同样索 move、绕行需 lazy 转换辅助件——unique_ptr
    // 零辅助胜出，代价一枚堆上节点，而协程帧本就在堆上）。get_return_object 的同类型
    // prvalue 直接初始化返回对象，同样不经移动（CWG2563）。
    explicit DeviceCoro(std::coroutine_handle<promise_type> h) noexcept : h_(h) {}
    DeviceCoro(const DeviceCoro &) = delete;
    DeviceCoro &operator=(const DeviceCoro &) = delete;

    // 析构 = 全类唯一手写逻辑，两拍：① 未结束先打 promise 取消入口 cancel_，让协程优雅退出
    //   到 co_return（finishRun 给设备发停机命令、摘出恢复器用掉，final_suspend 在干净栈上放锁）；
    //   ② destroy 释放帧。
    // 顺序铁律：cancel 必须在 destroy 之前——挂起协程直接 destroy 会把设备单槽里遗留的
    //   恢复器（捕获本续体）晾成悬垂：稍后看门狗超时/新 run 顶替触发 finishRun 时 resume
    //   已毁句柄 = UB。先 cancel 让 finishRun 当场摘出恢复器并用掉（one-shot），设备侧不再
    //   残留对本帧的引用。本口是全栈**唯一 destroy 站点**（h_ 私有 const）——"destroy 只
    //   发生在 done 帧"遂为机制事实：final_suspend 对完成路径全覆盖，绕过路径（挂起中
    //   destroy）本框架无门可走（锁侧另有幕僚 RAII 文明释放 + 令牌 weak 过期三线保底，见
    //   promise::final_suspend 注）。**句柄的笼子**（三十一裁 [用户："让 h_ 不要跑出 Coro
    //   和 Awaiter 构造的笼子"]）：h_ 唯二住址 = 本类（私有 const）与 AwaiterBase 续体槽
    //   （私有，take 出借仅为 resume 一瞬）——族外无人持 handle。
    // （二十六裁·补的 exchange 幂等与二十七裁的 swap 赋值整体退役：h_ 终身不换手，幂等由
    //   "语言对一个对象只调一次析构"结构性给出——无具名拆帧口可二连。）
    ~DeviceCoro()
    {
        if (!h_.done())
            (*h_.promise().cancel_)(); // ① 优雅退出（收掉当前挂起的等待）
        h_.destroy();                  // ② 释放帧
    }

    // 帧已结束（co_return 后停在 final_suspend）。"槽空闲"的另一半（判空）归包装持有者。
    [[nodiscard]] bool done() const { return h_.done(); }

private:
    const std::coroutine_handle<promise_type> h_; // 构造即持活帧，终身不换手
};

// ============================================================
// AwaiterBase — 等待器族根（二十九裁：核心行为定死，具体等待器只填两个私有虚）
//
// 共享正文 = await_suspend 三拍定序（本族的"机制"）：
//   ① 存续体（私有槽 h_，one-shot）；
//   ② 启动等待（私有虚 onStart，**收 promise 引用**——数据参数传递 [NVI 纪律]：Sleep 起表
//     / Run 递 meta+恢复器给设备 / TryLock 试锁即走；返 false = **不挂起**（启动失败，或
//     本就无等待），续体槽清空、promise 零残留，协程径直落 await_resume 取空/默认）；
//   ③ 启动成功才登记打断路径（enterAwait([this, h]{ onCanceled(h.promise()); })——promise
//     的 cancel_ 摘槽调之即打到派生类的私有虚，promise 引用随手递到 [两钩同权：打断路径
//     的凭据（如 RunAwaiter 的 finishRun(p.locker_.lock())）也现取现用，等待器零锁存]）。
// **登记期 = 挂起存活期**（本裁新立不变量，取代两条结构性辩护）：
//   · 登记在启动成功之后——启动失败的等待器不留登记（原先"先登记后启动"给 promise 留过
//     一枚捕获将亡等待器的闭包，靠"值捕设备指针+锁"续命辩护）；
//   · take() 摘续体同时 exitAwait() 注销登记——恢复过的等待器不留登记（原先正常完成后
//     ~Locker 的通知会打进一枚陈旧闭包，靠 finishRun 打空 no-op 辩护）。
//   两窗齐灭 ⇒ finishAwait_ 非空 ⟺ 某等待器正挂起存活 ⇒ 打断闭包捕 this **类型安全**，
//   不再逐条推理。
// 线程模型 [仅主]：挂起/恢复/取消全在主线程（打断两源 stop reset / releaseLock 级联皆主）
// ⇒ 续体槽裸 exchange 即 one-shot；两路唤醒（到点·交付 vs 取消）谁先摘到谁恢复，后到打空。
// NVI 纪律：h_ 私有、take() protected 原语、可变点全私有虚；await_ready / await_resume
// 归派生类（就绪条件与成果类型本就是政策）。两态封门：拷贝双删（态①），析构 =default 且
// protected 非虚（等待器是 co_await 全表达式临时量，永不经基类指针删除）。
// 族谱：TryLock（试锁，恒走 false 不挂起支）/ SleepAwaiter（定时）/ RunAwaiter（单设备）/
// 多设备扇出-join 等待器（未来，随多卡编排大轮：N 恢复器各自销账、末位打 take——本槽形状
// 已备）。**不存在例外**[用户，二十九裁·补]。
// ============================================================
class AwaiterBase
{
public:
    // 挂起协议共享正文（定死）。false = 不挂起。
    bool await_suspend(std::coroutine_handle<DeviceCoro::promise_type> h)
    {
        h_ = h;
        if (!onStart(h.promise()))
        {
            h_ = {};      // 未挂起，续体不留
            return false; // 径直落 await_resume（未登记，promise 零残留）
        }
        h.promise().enterAwait([this, h] { onCanceled(h.promise()); }); // 登记打断路径（此刻起 = 挂起存活期）
        return true;
    }

    AwaiterBase(const AwaiterBase &) = delete;
    AwaiterBase &operator=(const AwaiterBase &) = delete;

protected:
    AwaiterBase() = default;
    ~AwaiterBase() = default;

    // one-shot 摘取（两路唤醒共用）：摘到续体即 exitAwait() 注销打断登记（登记期 = 挂起
    // 存活期的另一半），空 = 已被另一路用掉。判空归调用方。
    [[nodiscard]] std::coroutine_handle<DeviceCoro::promise_type> take() noexcept
    {
        const auto once = std::exchange(h_, {});
        if (once)
            once.promise().exitAwait(); // 注销：此后 cancel_ 摘到空槽即 no-op
        return once;
    }

private:
    virtual bool onStart(DeviceCoro::promise_type &promise) = 0;    // 启动等待；false = 不挂起（启动失败 / 本就无等待）
    virtual void onCanceled(DeviceCoro::promise_type &promise) = 0; // 打断路径（cancel_ → finishAwait_ → 此；等待器必存活）

    std::coroutine_handle<DeviceCoro::promise_type> h_{}; // one-shot 续体槽
};

// ============================================================
// TryLock — 递交设备名单、promise 试锁（三十裁：语义三连收紧的终点——LockCallback 返取消
// 回调 → SelfLock 返锁 → 本件返 bool。锁本体不再出借，加锁/释放整体收进 promise：幕僚
// acquire 试锁、final_suspend 早放 + ~promise RAII 兜底；原独立 RAII 模板 Locker 与 SelfLock
// 皆消亡（Locker 以幕僚形态复活 [三十一裁]）。谱系前身：二十六裁
// 创建权移交 promise、二十九裁·补归族"不存在例外"）
//
// 用法（协程体首行）：`if (!co_await TryLock{ptz_, daq_}) co_return false;`——败了自觉退出
// （已锁部分由 final_suspend 释放，releaseLock 谓词保证未获者 no-op）；成了继续，锁段 =
// 剩余整条协程，无手动释放口（早放在 final_suspend、兜底在 ~promise 幕僚 RAII [三十一裁]）。
// 设备以 DeviceBase* 收口（锁口的公共非模板面），变参构造隐转，名单经 onStart 递给锁务
// 幕僚 p.locker_.acquire()。
// 族内形态：onStart 试锁取果、**恒返 false 不挂起**（试锁是同步动作——族根"本就无等待"
// 支的合法住户）；onCanceled 结构不可达（永不挂起 ⇒ 永无登记），空实现如实申告。
// ============================================================
class TryLock final : public AwaiterBase
{
public:
    template <typename... Devs>
    explicit TryLock(Devs &...devs) : devs_{&devs...} {} // 设备族引用收口成 DeviceBase* 名单

    bool await_ready() const noexcept { return false; } // 必经 await_suspend——够 promise 的唯一通道
    [[nodiscard]] bool await_resume() const noexcept { return ok_; }

private:
    bool onStart(DeviceCoro::promise_type &p) override
    {
        ok_ = p.locker_.acquire(devs_); // 名单递交锁务幕僚（三十一裁）
        return false;                   // 恒不挂起：试锁是同步动作，取果即走
    }
    void onCanceled(DeviceCoro::promise_type &) override {} // 结构不可达：永不挂起 ⇒ 永无登记

    const std::vector<DeviceBase *> devs_;
    bool ok_ = false;
};

// ============================================================
// SleepAwaiter — 可打断的协程定时等待（2026-07-19 二十四裁：Sleep 伪设备整族退役的继任；
// 二十九裁归族——挂起骨架上移 AwaiterBase，本类只剩两个私有虚 + 一张表）
//
// 出身：当年为"协程裸睡无法接受外部打断"造了一整族伪设备（六件套 + worker 线程 + cv 截止
// 表）——用户复盘"**用力过猛了**"：真正被消费的机能只有"可打断的到点恢复"，两个 lambda
// 的事 [用户设计]——到点路（onStart 起单发 QTimer，**成员即表**：等待器活在协程帧里，寿命
// 覆盖挂起期）+ 打断路（onCanceled 停表摘续体）。伪设备白得的其余机能对定时等待全是空转，
// 一并退役；Locker 组随之缩为真设备组。
// 两路互斥：打断路**先停表再摘续体**（同线程，停后必无迟到 timeout）；到点后迟来的 cancel
// 因 take 已注销登记，摘到空槽即静默（族根不变量）。帧亡表亡（成员），无迟到回调
// （connect receiver = 表自身）；协程帧亡后锁回调打不进来（cancel_ 独苗随 promise 亡）。
// ============================================================
class SleepAwaiter final : public AwaiterBase
{
public:
    explicit SleepAwaiter(const int ms) : ms_(ms) {}

    // ms ≤ 0：无可等——不挂起，按"睡满"直落 await_resume。
    [[nodiscard]] bool await_ready() const noexcept { return ms_ <= 0; }

    // true = 睡满到点，false = 被打断（对齐 RunAwaiter"空 = 取消"的判形，协程据此 co_return）。
    [[nodiscard]] bool await_resume() const noexcept { return !canceled_; }

private:
    // 到点路径：单发表，触发即摘续体唤醒（timeout 只在事件循环转动时派发——await_suspend
    // 返回、协程真挂起之后，无"未挂起先唤醒"竞态）。定时等待必挂起，恒真。
    bool onStart(DeviceCoro::promise_type &) override
    {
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

// ============================================================
// RunAwaiter<DeviceT> — 单设备等待器（meta 进、成果出；"meta+回调再包一层就是变相 Task"——
// RunState 已随用户裁决拆散，设备直接收 shared<const MetaT> + one-shot 恢复器 + 锁。
// 二十九裁归族——挂起骨架上移 AwaiterBase，本类只剩两个私有虚 + 三件行李）
//
// 以 shared_ptr<const MetaT> 拥有 meta（唯一事实源）——**设备也持一份 shared**（2026-07-17
// 用户裁"RunState 里的 MetaT 不能是弱引用"）：meta 是 const 的，两家共持无碍。
//
// **纯桥接（四十续瘦身：主动知识与看门狗回迁设备层——启动/停机命令由 Device::start
// 从 build 口就地衍生、看门狗 QTimer 常驻 Device 成员）**：onStart 只做三件事——持股 meta、
// 就地成形恢复器、把三样递给 Device::start；onCanceled 打**带锁校验的公开口
// finishRun(p.locker_.lock())**，与 start 对称：持锁者开 run、持锁者收 run（设备收 run
// 摘出恢复器闪 null，经同一条交付路恢复协程——本类不自我 resume）。**鉴权凭据两处都现取
// promise 幕僚**（三十裁锁不出借：本类零锁存，ctor 的 lock 形参随 SelfLock 消亡）。
//
// 恢复器仍装**独苗 Resumer、以 shared_ptr 递交**（2026-07-18 十七裁"罪在回调"：禁拷贝 +
// 份额递交，设备侧换 RunState 载体拷的是份额；另案"h 作静态"被否 [用户]：同类型等待器全局
// 只许一个挂起——多卡扇出即撞死）。**one-shot 态迁居族根续体槽**（二十九裁）：闭包只捕
// this 打 take()，即便闭包有复本也共享同一只槽，双 resume 类型上不可能（较"态在闭包里"
// 更强一层）。捕 this 安全：登记期 = 挂起存活期（族根不变量），交付与打断都只在挂起期打进来。
// ============================================================
template <typename DeviceT>
class RunAwaiter final : public AwaiterBase
{
public:
    using MetaT = typename DeviceT::MetaType;

    // 主构造：meta 以 shared<const> 入（协程要留原件到投帧处时用——同一对象零拷贝共享）。
    RunAwaiter(DeviceT &dev, std::shared_ptr<const MetaT> meta)
        : dev_(dev), meta_(std::move(meta))
    {
    }

    // 便捷构造：值语义 meta 就地上抬（协程不留原件的场合——Serial 指向）。
    RunAwaiter(DeviceT &dev, MetaT meta)
        : RunAwaiter(dev, std::make_shared<const MetaT>(std::move(meta))) {}

    bool await_ready() noexcept { return false; }

    // 交付成果 FramePtr（shared<const>）：官邸 onRX 的判齐帧（它自己那份处理/保存管线已在
    // 判齐当场就地投出，与本通道各走各的），协程侧只读消费（判成败——空 = 取消/断联/超时）。
    [[nodiscard]] FramePtr await_resume() noexcept { return std::move(result_); }

private:
    // 启动等待：start 失败 → false 不挂起，协程径直进 await_resume 取空（交付槽为空；族根
    // 不留登记，promise 零残留）。主动知识衍生与看门狗上表都在设备层 start 体内（四十续回迁）。
    bool onStart(DeviceCoro::promise_type &p) override
    {
        return dev_.start(
            meta_, // 拷 shared 给设备（两家共持同一个 const 原件——唯一事实源，零拷贝）
            std::make_shared<Resumer>([this](FramePtr frame)
            {
                if (const auto once = take()) // one-shot：族根槽摘取，同步注销打断登记
                {
                    result_ = std::move(frame); // 向等待器提交数据
                    once.resume();              // 向句柄恢复协程
                }
            }), // 独苗闭包 + 份额递交（十七裁）——设备侧换 RunState 载体拷的是份额，不裂 one-shot
            p.locker_.lock()); // 鉴权凭据现取幕僚（三十/三十一裁：锁不出借）
    }

    // 打断路径：收设备的 run（摘出恢复器闪 null → 上面同一条交付路恢复协程）。**不再上溯
    // DeviceBase***——本类手里 DeviceT 是现成的具体类型直接打，原公开纯虚 stop() 即因此消亡。
    void onCanceled(DeviceCoro::promise_type &p) override { dev_.finishRun(p.locker_.lock()); }

    DeviceT &dev_;
    const std::shared_ptr<const MetaT> meta_; // 唯一事实源（设备共持同一原件）
    FramePtr result_;                         // 交付槽（恢复器写、await_resume 取走）
};
