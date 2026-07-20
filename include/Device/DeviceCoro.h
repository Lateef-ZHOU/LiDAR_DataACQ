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
// DeviceCoro.h — 设备栈的协程调用面：可取消的 DeviceCoro + 等待器（promise 担纲执行上下文）
//
// 定位：设备栈原生 API 是寿命形状的（Device::start 收规格换 rs 强份额，交付经 rs 一门、
// 停止即弃 rs [三十八裁]）——本文件把它翻译成 `co_await RunAwaiter{dev, meta}`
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
//     挂起存活期**，闭包捕等待器 this 安全 [二十九裁]）；单设备版把 shared<const MetaT>
//     （唯一事实源）交给 Device::start 换回 **rs 强份额**（run 本体所有权——三十八裁弱持），
//     装续体进 rs 值槽后挂起，恢复时经 rs 取结果。
//   · promise（定制句柄，frame 寿命）—— run 域零参与（打断经盲调用闭包，不持 run 句柄
//     [2026-07-17]；**锁域收归** [三十裁用户改判："把注册的设备递交给 Coro，Coro 尝试加锁"]）：
//     持三件——**登记值槽 finishAwait_**（族根启动成功后装"怎么收掉当前等待"、take 清空
//     ——三十八裁回归 exchange 值槽）、**取消入口闭包 cancel_**（std::function [三十八裁
//     UniqueFn 退役]；内容 = exchange 摘槽调之；三十三裁起身兼锁令牌）、**锁下名单 devs_ + 锁务二口
//     acquire/release**（三十六裁幕僚解散 [用户："DeviceLock 去皮后 Locker 是不是也没那么
//     必要了"]——幕僚仅余令牌复份 + 名单 + 二口，收归 promise 本体；final_suspend 早放防
//     僵尸帧占设备、帧亡令牌 weak 过期二线兜底）。**这与
//     dispatch_ + run_ 同一套路**：const 闭包一次注册永不换手，只换它读的可变槽。打断两源
//     殊途同归 cancel_：手动 stop（持有者槽 reset() → ~DeviceCoro）+ **设备扔锁**
//     （锁 weak promote 即 cancel_——桥壳合一 [三十三裁]，见 DeviceBase 的 DeviceLock 注）。打断的 resume
//     由等待器经 rs 交付口完成（(*rs)({}) 空帧即取消——三十八裁"取消 = 析构"，设备零参与），
//     promise 是 durable 的，故全程无"resume 必须最后一句"踩踏。
//
// DeviceCoro 本身退化为纯协程寿命持有者（eager 启动 + 析构唯一拆帧 + done——不可拷不可动，
// 空/换/停的槽语义外包给持有方的 unique_ptr 包装，停止 = slot.reset() [二十八裁]）。
// ============================================================
class DeviceCoro
{
public:
    // （原嵌套幕僚类 Locker 已随三十六裁解散 [用户："DeviceLock 去皮后 Locker 是不是也没
    //   那么必要了？"]——三十三裁桥壳合一后它仅余三物：cancel_ 强份额**复份**（promise 自家
    //   成员，零新信息）、锁下名单、acquire/release 二口——名单与二口收归 promise 本体，复份
    //   蒸发。~Locker RAII 兜底一并退役：它守的"协程死时总能放锁"[三十一裁] 已是**类型事实**
    //   ——令牌即 cancel_（promise 成员），帧亡令牌亡、设备 weak 过期、lockMatches 当空闲；
    //   且 lockMatches 是设备 lock_ 的唯一读者，**过期 ≡ 空，急清与缓过零功能差**。）

    struct promise_type
    {
        // finishAwait_：**登记值槽**（三十八裁回归二十六裁 exchange 原形 [用户案]——三十二裁
        // 弱存储的动因 [析构期放锁通知链打进捕死等待器的闭包] 已随三十六裁死：释放只在
        // final_suspend、析构期无人叫槽，槽在析构中只被销毁不被调用。原名 cancelFn_（二十六
        // 裁正名）；族根启动成功后 enterAwait 装入、take 时 exitAwait 清空；drain **摘出先于
        // 调用**——exchange 打空天然保护执行中闭包不被自清。登记期 = 挂起存活期不变量照旧
        // （登记闭包捕等待器 this，挂起期恒活）。白赚：原 finish_ 强引用成员与每 await 一次
        // make_shared 全免（[this,h] 两指针 SBO 大概率零堆）。本槽仍是 DeviceBase 公开纯虚
        // stop() 消亡的直接原因（类型擦除发生在闭包边界，共同基类不必背虚口）。[仅主]。
        std::function<void()> finishAwait_;

        // cancel_：**取消入口 = 排空闭包本体**（二十六裁：原 promise::cancel() 薄转发合并入此；
        // 三十八裁 UniqueFn 退役——底型 std::function：one-shot 归槽不归闭包，本闭包**多发
        // 耐用**[排空泄压阀——协程一生跨多次 await，手动 stop / 设备扔锁两源反复打；exchange
        // 的是登记槽不是自己 [用户案核账修正：字面自耗则第二次 await 的取消打空炮]]）。内容 =
        // **exchange 摘槽调之**（摘出先于调用——执行中闭包不被自清；空槽即静默 [final_suspend
        // 放锁那次通知正是打空的一发]）。**shared 壳 = 身份 + 寿命**（三十三裁桥壳合一：控制
        // 块即 identity，设备 lockMatches 比对、weak 观测的就是它；promise 亡则闭包亡，晚到
        // 通知 promote 空即静默——壳与可拷性无关，省不得）；捕 this 安全 = "强引用唯一在本帧，
        // 闭包寿命 = 帧寿命"。[仅主]。
        const std::shared_ptr<std::function<void()>> cancel_ =
            std::make_shared<std::function<void()>>([this]
            {
                if (const auto fn = std::exchange(finishAwait_, nullptr))
                    fn();
            });

        // devs_：**锁下名单**（三十六裁幕僚解散——锁务收归 promise 本体：令牌即 cancel_
        // [三十三裁桥壳合一]，幕僚那份强份额是自家成员的复份；原"声明必须末位"的析构序
        // 约束随 RAII 兜底一并蒸发）。锁不出借（三十裁）：等待器直取 p.cancel_ 作凭据、
        // TryLock 经 p.acquire() 递名单；寿命 = 协程帧——**一帧一锁即 per-run**。[仅主]
        std::vector<DeviceBase *> devs_;

        // 试锁：登记全体（append——分批合法，release 放并集 [MultiRun 槽位如故]）+ 逐台
        // tryLock 短路（先败即返 false，已锁部分留名单待 final_suspend 统一释放）。vector
        // 而非变参（用户问核，原幕僚注迁此）：pack 过不了 onStart 虚关卡（虚函数不能是模
        // 板）、**成员化即单型化**（DeviceBase* 即现成零开销擦除）、且锁务对静态类型零消费；
        // 变参只活在 TryLock 构造隐转那一瞬。凭据即 cancel_（令牌桥壳合一）。
        bool acquire(const std::vector<DeviceBase *> &devs)
        {
            devs_.insert(devs_.end(), devs.begin(), devs.end());
            for (auto *d : devs)
                if (!d->tryLock(cancel_))
                    return false;
            return true;
        }

        // 放锁（幂等）：releaseLock 谓词保未获/他占/断联全 no-op；清名单后二次进来零循环。
        // 唯一显式调用点 = final_suspend（早放）——猝死路径由令牌寿命兜底，无第二释放口。
        void release() noexcept
        {
            for (auto *d : devs_)
                d->releaseLock(cancel_);
            devs_.clear();
        }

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
        // 完成路径走到本口——挂起中 destroy 帧会绕过（只析构在场局部量与 promise）。该路径
        // 结构性收敛（三十六/三十八裁形态）：锁由**令牌寿命**兜底（令牌 = cancel_ 系 promise
        // 成员，帧亡即亡——设备 weak 过期、lockMatches 当空闲 [唯一读者，过期 ≡ 空]；野蛮释放
        // 二线 [三十裁·补原位]）；**run 由 rs 寿命兜底**（rs 强引用住帧内等待器——帧亡 rs 亡、
        // 设备弱桩过期即 idle，看门狗 promote 失败静默：原"僵尸 run 重发"语义账随弱持一并销
        // [三十八裁]）。残余仅"晚到打进携死引用的槽"一类——no-door 档（本框架无此门：h_ 私有
        // const、全栈唯一 destroy 站点前置
        // cancel，**destroy 只发生在 done 帧上**是机制事实而非纪律。suspend_always 留住帧，
        // DeviceCoro 负责 destroy。
        std::suspend_always final_suspend() noexcept
        {
            release(); // 早放（幂等）——唯一显式释放点（防 done 帧滞留期占设备，令牌寿命兜不了这个）
            return {};
        }
        void return_value(bool) noexcept {}    // 锁的释放不在此——final_suspend 全路径覆盖
        void unhandled_exception() noexcept {} // 协程体不抛；兜底吞掉（出口仍经 final_suspend）

        // （试锁/放锁即上二口——TryLock 递名单打 p.acquire()，协程侧无手动释放口：早放在
        //   final_suspend、兜底在令牌寿命 [三十六裁幕僚解散]。）

        // 记/销"当前挂起的收尾动作"对称口（原 enterAwait(DeviceBase*) 的继任：句柄换成盲调用
        // 闭包，promise 遂对设备零认知；exitAwait 随二十九裁新增——AwaiterBase::take 摘续体时
        // 注销登记；三十八裁值槽形：收闭包按值 move 装入，原 shared 交接/weak 存储仪式退役）。
        void enterAwait(std::function<void()> fn) noexcept { finishAwait_ = std::move(fn); }
        void exitAwait() noexcept { finishAwait_ = nullptr; }

        // （原 ~promise_type{ exitAwait(); } 拆引信析构已随三十二裁退役；三十二裁弱存储本身又
        //   随三十八裁回归值槽——安全根据换轨：析构期通知链已不存在 [三十六裁]，槽在析构中
        //   只被销毁不被调用。promise 保持零手写特殊成员。）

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
    //   到 co_return（等待器经 rs 交付口收自己的等待 [空帧即取消——三十八裁]，final_suspend
    //   在干净栈上放锁 + 经放锁钩子发停机命令）；② destroy 释放帧。
    // 顺序铁律：cancel 必须在 destroy 之前——先 cancel 让挂起中的等待器体面收场（one-shot
    //   经 rs 值槽），随后帧亡 rs 亡、设备弱桩过期即 idle。（原"悬垂恢复器 UB"与"僵尸 run
    //   重发"两账皆已销——弱桩下设备对本帧零残留引用，看门狗 promote 失败静默；铁律余下的
    //   是**礼数账**：不 cancel 就 destroy 只是少发一次停机命令 [锁令牌过期兜底锁面]。）
    //   本口是全栈**唯一 destroy 站点**（h_ 私有 const）——"destroy 只发生在 done 帧"遂为
    //   机制事实：final_suspend 对完成路径全覆盖，绕过路径（挂起中 destroy）本框架无门可走
    //   （锁侧幕僚 RAII 文明释放 + 令牌 weak 过期三线保底，见 promise::final_suspend 注）。
    //   **句柄的笼子**（三十一裁 [用户："让 h_ 不要跑出 Coro 和 Awaiter 构造的笼子"]）：
    //   h_ 唯二住址 = 本类（私有 const）与 AwaiterBase 续体槽（私有，take 出借仅为 resume
    //   一瞬）——族外无人持 handle。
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
//   ③ 启动成功才登记打断路径（打断闭包 [this, h]{ onCanceled(h.promise()); } **值装** promise
//     登记槽 [三十八裁值槽形——独苗 make_shared / finish_ 强引用 / weak 交接仪式退役，两指针
//     SBO 大概率零堆]——promise 的 cancel_ 排空槽调之即打到派生类的私有虚，promise 引用随手
//     递到 [两钩同权：打断路径也现取现用，等待器零锁存]）。
// **登记期 = 挂起存活期**（二十九裁立不变量）：
//   · 登记在启动成功之后——启动失败的等待器不留登记；
//   · take() 摘续体同时 exitAwait() 注销登记——恢复过的等待器不留登记（早清）；
//   · drain **摘出先于调用**（exchange 打空再调）——执行中闭包不被自清；捕 this 安全由两条
//     协议 + "析构期无人叫槽"[三十六裁] 给出（三十二裁弱存储的类型担保随值槽回归让位结构
//     担保——no-door 档，与三十八裁全案同档）。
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
        // 登记打断路径（此刻起 = 挂起存活期）：值槽直装（三十八裁——原 make_shared 独苗 +
        // finish_ 强引用 + weak 交接仪式退役；[this, h] 两指针 SBO 大概率零堆）。
        h.promise().enterAwait([this, h] { onCanceled(h.promise()); });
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
    // （原 finish_ 打断闭包强引用成员已随三十八裁值槽形退役——闭包本体值住 promise 登记槽，
    //   寿命 = 登记期 = 挂起期如故。）
};

// ============================================================
// TryLock — 递交设备名单、promise 试锁（三十裁：语义三连收紧的终点——LockCallback 返取消
// 回调 → SelfLock 返锁 → 本件返 bool。锁本体不再出借，加锁/释放整体收进 promise：
// p.acquire 试锁、final_suspend 早放 + 令牌寿命兜底；原独立 RAII 模板 Locker 与 SelfLock
// 皆消亡（幕僚形态复活 [三十一裁] 亦随三十六裁解散——锁务归 promise 本体）。谱系前身：
// 二十六裁创建权移交 promise、二十九裁·补归族"不存在例外"）
//
// 用法（协程体首行）：`if (!co_await TryLock{ptz_, daq_}) co_return false;`——败了自觉退出
// （已锁部分由 final_suspend 释放，releaseLock 谓词保证未获者 no-op）；成了继续，锁段 =
// 剩余整条协程，无手动释放口（早放在 final_suspend、兜底在令牌寿命 [三十六裁]）。
// 设备以 DeviceBase* 收口（锁口的公共非模板面），变参构造隐转，名单经 onStart 递给
// p.acquire()。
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
        ok_ = p.acquire(devs_); // 名单递交 promise 锁务口（三十六裁幕僚解散）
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
// RunAwaiter<DeviceT> — 单设备等待器（meta 进、成果出；二十九裁归族——挂起骨架上移
// AwaiterBase，本类只剩两个私有虚 + 三件行李）
//
// **三十八裁 RunState 弱持形：run 本体强引用唯一住本类 rs_**——设备 start 造 rs、上弱桩、
// 返强份额（归属定型补完到 run 本体：锁令牌寿命 = 帧，run 令牌寿命 = 挂起期）。等待器亡 →
// rs 亡 → 设备弱桩过期 → worker 下一包即 idle——**取消 = 析构，设备零参与**[用户："上层欲
// 停设备不用再调设备指令，直接清除状态"]；原独苗 Resumer / deliver / finishRun 通道整族退役。
//
// 交付一门：RunState::operator()(QByteArray)——**空帧即取消信号**，交付与取消同门仲裁
// （rs 续体值槽 exchange 即 one-shot [仅主]）。onStart 两拍：dev.start(meta, p.cancel_) 换 rs
// （空 = 拒收不挂起）→ 装续体（rs->resume_ = 摘族根槽即 resume——one-shot 双门 [rs 值槽
// exchange + take]；同主线程序列化担保队列交付不早于挂起完成）。onCanceled：(*rs_)({})。
// 恢复后 await_resume 经 rs 取结果（本类持股 rs 至析构——worker 在飞 feeding 的 promote
// 份额短暂续命 rs [用户：允许]，递交侧投弱不投强 [dispatch_ ④]，误交付结构性静默）。
// **鉴权凭据直取 p.cancel_**（令牌即取消闭包 [三十三裁桥壳合一]；三十裁锁不出借如故）。
// ============================================================
template <typename DeviceT>
class RunAwaiter final : public AwaiterBase
{
public:
    using MetaT = typename DeviceT::MetaType;
    using RunStateT = typename DeviceT::RunState; // run 本体型（设备模板 public 词汇——所有权人须具名）

    // 主构造：meta 以 shared<const> 入（协程要留原件到投帧处时用——同一对象零拷贝共享）。
    RunAwaiter(DeviceT &dev, std::shared_ptr<const MetaT> meta)
        : dev_(dev), meta_(std::move(meta))
    {
    }

    // 便捷构造：值语义 meta 就地上抬（协程不留原件的场合——Serial 指向）。
    RunAwaiter(DeviceT &dev, MetaT meta)
        : RunAwaiter(dev, std::make_shared<const MetaT>(std::move(meta))) {}

    bool await_ready() noexcept { return false; }

    // 交付成果 QByteArray（COW 裸值 [三十五裁]）：住 rs 交付槽——空帧 isEmpty = 取消/断联/拒收
    // （官邸自家处理/保存管线已在判齐当场就地投出，与本通道各走各的）。
    [[nodiscard]] QByteArray await_resume() noexcept
    {
        return rs_ ? std::move(rs_->result) : QByteArray{}; // 拒收路 rs 空——判空归本所有权人
    }

private:
    // 启动等待：start 返空 → false 不挂起，协程径直取空（族根不留登记，promise 零残留）。
    // 主动知识衍生与看门狗上表都在设备层 start 体内（四十续回迁）。
    bool onStart(DeviceCoro::promise_type &p) override
    {
        rs_ = dev_.start(meta_, p.cancel_); // 换回 run 本体强份额（凭据即令牌——三十三裁）
        if (!rs_)
            return false; // 拒收（被占/未连/命令没发出去）：不挂起
        rs_->resume_ = [this] // 装续体（rs 不背等待器寿命账：晚到由"投弱 + 槽已空"双门封死）
        {
            if (const auto once = take()) // one-shot：族根槽摘取，同步注销打断登记
                once.resume();            // 成果已由 operator() 先落 rs->result
        };
        return true;
    }

    // 打断路径：空帧走同一交付口（rs 值槽仲裁；外围撤除在放锁钩子——本类零设备调用
    // [取消 = 析构]。原 finishRun(p.cancel_) 通道随三十八裁退役）。
    void onCanceled(DeviceCoro::promise_type &) override { (*rs_)({}); }

    DeviceT &dev_;
    const std::shared_ptr<const MetaT> meta_; // 唯一事实源（设备 rs 共持同一原件）
    std::shared_ptr<RunStateT> rs_;           // run 本体强引用（唯一）——设备弱桩观测（三十八裁）
};
