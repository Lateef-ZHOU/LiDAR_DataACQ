#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>
#include <QByteArray>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QTimer>
#include "Device/HandleBase.h" // Handle<> / DataCallback / FramePtr（RXRuling·TXRuling 现只 Handle 层用，本层 onRX 返 FramePtr）

// ============================================================
// UniqueFn<Sig> — **独苗闭包载体**（十七裁 Resumer 始案，2026-07-19 十八裁泛化——"这个漏洞
// 不光在这，在所有我们想 one-shot 的回调中都普遍存在"[用户]）
//
// 病：闭包经 std::function 值语义流转，**拷贝闭包即拷贝闭包私产**——捕获的续体/指针与
// exchange 位随份数翻倍：one-shot 态分裂，两份都被调即双触发 [UB]；且值拷贝让闭包**逃出
// 持有者的寿命纪律**（谁都可能攥着一份晚调，捕获的 this 悬垂只差一步结构漂移）。
// 药（对"想 one-shot / 想唯一"的回调一体适用）：
//   ① **闭包本体禁拷贝**——态在类型上唯一，"分裂"编译不过；
//   ② **智能指针递交**——流转的是份额：共担者拷 shared（Resumer/DoneFn——新旧载体共用同
//     一只），旁观者存 weak（DeviceLock 的锁回调——寿命的账归闭包主人，主人亡则 promote
//     空，晚到的调用结构性静默）。
// 内里仍是类型擦除的 std::function（要擦的是造闭包那一方的类型），但藏私有、无出口——
// 禁拷贝由外壳担保。operator() 非 const：one-shot 自变是这类器件的本性。
// （判免面：多次回调的流式口 [onData_/dispatch_] 与从不外借的栈局部 [feed 桥] 不在此列；
//   promise 的 finishAwait_（原名 cancelFn_）亦判免——见其注，"扳机无状态 + 靶子自带放重入"。）
// ============================================================
template <typename Sig> class UniqueFn; // 只以函数签名形态特化（UniqueFn<void(int)> 等）

template <typename R, typename... Args>
class UniqueFn<R(Args...)>
{
public:
    explicit UniqueFn(std::function<R(Args...)> fn) : fn_(std::move(fn)) {}
    UniqueFn(const UniqueFn &) = delete;
    UniqueFn &operator=(const UniqueFn &) = delete;

    R operator()(Args... args) { return fn_(std::forward<Args>(args)...); }

private:
    std::function<R(Args...)> fn_; // 闭包私产（one-shot 态）在此，仅此一份——外壳禁拷贝担保
};

// ============================================================
// DeviceLock — 模块级排他令牌（纯 identity 令牌，非 QObject）
//
// 没有任何按设备区分的状态——单一类型即可。每次 run 由协程内的 Locker 现场 new 一把
// （非持久复用），名下多台设备的弱引用都指向同一把（单轴 = GMB + DAQ 共享）。
// 锁的唯一强引用在 Locker：协程出口 ~Locker 释放，锁随之死，所有 weak 过期。
// 禁拷贝，object identity 即权限。
//
// **取消桥复活，但改由锁自己带回调**（2026-07-17 用户裁；原桥于 2026-07-14 三层分离时
// 随断联连坐一并处决 [registerSuspend / requestCancel / onCancel_ 死代码化删除]，因当时
// "设备断联 → 唤醒挂起协程"的触发源消失）。今触发源回来了——**设备主动扔锁**
// （onConnectionChanged 断开级联 / ~Device 兜底）需要让协程知道，故锁自带一个回调：
//   · 回调 = 协程 promise 的取消入口 **cancel_**（promise 独苗持有的 UniqueFn<void()>，内容 =
//     摘可变槽 finishAwait_ 调之——十八裁指针化：本锁只收 weak 份额，见类内注）；
//   · **promise 出生自造本锁、回调焊死**（二十六裁创建权移交——原"Locker 造锁装回调"的
//     取出-安装-放回消亡），DeviceBase::releaseLock 摘出本锁后调它；
//   · 协程遂**不必持设备句柄**（"我不想让协程对象也参与到设备操作"[用户]）——它只握一个
//     盲调用的 std::function，由等待器族根在启动成功后登记为 [awaiter]{ onCanceled(); }
//     （单设备版内容 = dev.finishRun(lock)；登记期 = 挂起存活期 [二十九裁]）。
// 这正是 dispatch_ + run_ 的同一套路：**const 闭包一次注册永不换手，只换它读的可变槽**。
// 协程取消现有两源：手动 stop（持有者协程槽 reset → ~DeviceCoro）+ 设备扔锁（本回调）；看门狗超时不再
// 是取消源——它改作**超时重发**（见 Device::onWatchdogTimeout）。
// ============================================================
class DeviceLock
{
public:
    // onReleased = 持有者给的"锁被设备扔了"通知口（协程取消入口 cancel_ 的 **shared 份额**——
    // 十八裁指针化，见 UniqueFn 注与下方成员注）；裸路径可传空。收 shared、存 weak（观测不续命）。
    // 造点唯一 = promise NSDMI（二十六裁：出生自造、回调焊死）。
    explicit DeviceLock(std::shared_ptr<UniqueFn<void()>> onReleased) : onReleased_(onReleased) {}
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;

    // 通知持有者：**promote-or-silence**。闭包唯一强引用在 promise（cancel_ 捕 promise this，
    // 寿命必须绑它）——promise 亡则闭包亡、promote 空，**打给死协程的通知结构性静默**（原值
    // 拷贝版的安全全靠"锁 ⊆ Locker ⊆ 帧、promise 最后亡"的结构推理兜底 [十八裁：靠推理不靠
    // 类型，与 Resumer 同病]）。判空 + 解引用皆归本消费端（代客解引用禁令）。
    void notifyReleased() const
    {
        if (const auto fn = onReleased_.lock())
            (*fn)();
    }

private:
    // 协程取消入口 cancel_ 的 **weak 观测**（十八裁指针化：原 `const std::function` 值拷贝——
    // 捕 this 的闭包逃出 promise 的寿命纪律。今闭包唯一强引用归其主人 promise，本锁观测不
    // 续命——对仗设备 weak 观测本锁的既有形制）。const：一次注册，永不换手。
    const std::weak_ptr<UniqueFn<void()>> onReleased_;
};

using DeviceLockPtr = std::shared_ptr<DeviceLock>;

// ============================================================
// DeviceBase — 设备非模板基类：锁层骨架（NVI）+ identity 鉴权
//
// 把"不碰模板"的锁职责收成一条直线基类——取代旧的 ICancellable 旁支 + 独立的
// DeviceManager 层。加锁 / 放锁的逻辑（lockMatches 判定 + lock_ 增删）是模板无关的，
// 落在这；唯独触及设备模板的一件事——"下级是否就绪"——以私有虚钩子 onPreLock 下放给
// 模板层 DeviceCore<H,M> 实现（覆写可留私有——访问控制只管调用不管覆写）。
// tryLock / releaseLock 有真骨架故保持公开非虚。
//
// **本层已无运行期多态载体**（2026-07-17 用户裁："virtual void stop() 这个没必要了……
// 现在协程对象可以 lambda 盲调了……**甚至 DeviceBase 只是作为 Device 类的弱分层**"）：
// 原公开纯虚 stop 存在的唯一理由是"协程握一个 DeviceBase* 好虚分派停设备"——而 promise
// 如今握的是**类型擦除的 std::function**（等待器就地成形，那儿具体类型现成），共同基类
// 的虚口遂失去存在理由，删。本层从此**只是分层**（锁的契约面），不是谁的多态入口——
// 与"基类是给开发者看的契约，不是 runtime 多态载体"同判例。
//
// ── NVI 纪律（全栈基类统一）──：protected 域只放 const 数据（statusBar_）；锁谓词与 lock_
// 全私有，以 friend 白名单仅授权框架中层 DeviceCore<H,M>（friend 不随继承传递——具体设备摸不到）。
//
// QObject：本基类即承载 QObject，使 QObject ← DeviceBase ← DeviceCore<H,M> 成一条直线
// （invokeMethod / connect 都靠它）。本层无自有 signals/slots，不需 Q_OBJECT。
//
// 鉴权——对外只有两种口径，共用锁谓词 lockMatches(p)=空闲 OR 锁匹配：
//   ① 严格（tryLock / DeviceCore::start）= lockMatches + 下级就绪（onPreLock→handle.isOpen）
//   ② 宽松（releaseLock / finishRun(lock)）= lockMatches（不查就绪，收尾清理也要能跑）
//   · 空闲时任何锁（含 null）都过 lockMatches —— release/收 run 是 no-op，无害。
//   · 设备被 A 占用时 B（或 null）过不了 —— 跨模块 kill 天然失效。
// ============================================================
template <typename HandleT, typename MetaT, typename RunT> class DeviceCore; // 前向声明：friend 白名单用（RunT 默认实参在定义处）

class DeviceBase : public QObject
{
public:
    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar) {}

    // 锁态兜底就住这儿（用户裁："releaseLock 不包含虚函数吧，那可以把 releaseLock 放到
    // 基类"）——锁是本层的成员，本层收，不必劳动 ~Device。**本口无虚调用**故析构期安全：
    // 摘出 + 叫回调，回调是协程给的、打到别处去（真打回本设备就是 finishRun(lock)，但那时
    // 协程早已先亡 [~RUNManager 协程成员先于设备析构] → 闭包已空 → 静默）。
    ~DeviceBase() override { releaseLock(); }

    // 加锁（严格口径：lockMatches + 设备已连）。实现见类外。
    [[nodiscard]] bool tryLock(const DeviceLockPtr &lock);

    // 归还锁（**验证版**，唯一调用方 = ~Locker：协程出口）。实现见类外。
    void releaseLock(const DeviceLockPtr &lock) noexcept;

    // （原公开纯虚 stop() 已删——协程改握类型擦除闭包，共同基类的虚口失去存在理由；
    //   收 run 的对外口是 DeviceCore::finishRun(lock)，与 start(…, lock) 对称。见类注。）
    // （成果的处理/保存链路已前移官邸 onRX：判齐当场就地 consume——协程零投帧动作。）

protected:
    // 归还锁（**无验证版**——"释放锁是 Device 的权利，开一个无验证版本的 releaseLock 给
    // Core"[用户裁]）：设备**自己**扔锁时走它（DeviceCore 的断开级联 / ~Device 兜底）。
    // 实现见类外。
    void releaseLock() noexcept;

    // 唯一 protected 成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

private:
    // 框架中层白名单：锁谓词 / lock_ 仅 DeviceCore<H,M> 可触（friend 不随继承传递——具体
    // 设备摸不到）。**改为 DeviceCore**（用户裁："带锁检验的 start 函数也放 Core，放这儿
    // 没意义"）：带锁校验的两口 start / finishRun(lock) 都在那层，上半 Device 只管看门狗与
    // 命令，根本不碰锁。
    template <typename H, typename M, typename R> friend class DeviceCore;

    // ── 私有虚可变点：由模板层 DeviceCore<H,M> 实现 ──
    // **加锁的前置钩子**（原名 deviceIsOpen——用户裁："语义是正确的，但不对称，它其实和
    // onPreStart 对称，那不妨改名 onPreLock"）：两口一个形状——"某件事即将开始，备好了没？"
    //   · onPreLock()      —— **锁**即将加上（本口，答案 = 下级就绪 [handle.isOpen]）
    //   · onPreStart(meta) —— **run** 即将开始（DeviceCore 的口，答案 = 启动命令发出去了没）
    // 层级不变量落在本口：上级加锁的前提是下级已激活。
    [[nodiscard]] virtual bool onPreLock() const noexcept = 0;

    // 锁谓词：自身未加锁（空闲）或锁匹配。releaseLock / finishRun(lock) 直接用。
    [[nodiscard]] bool lockMatches(const DeviceLockPtr &p) const noexcept
    {
        return lock_.expired() || lock_.lock() == p;
    }
    // 严格谓词：锁验证 + 下级就绪。tryLock 与中层 DeviceCore::start 用。
    [[nodiscard]] bool canEngage(const DeviceLockPtr &p) const noexcept
    {
        return lockMatches(p) && onPreLock();
    }

    std::weak_ptr<DeviceLock> lock_; // 本设备的弱锁（identity 鉴权；绝不对外泄露）
};

// ============================================================
// DeviceBase — inline 实现
// ============================================================

// 加锁 ── 严格口径：canEngage（lockMatches + onPreLock）通过则持有锁。
// 失败（设备被他人占用 / 未连接）即返 false，不改变状态。
inline bool DeviceBase::tryLock(const DeviceLockPtr &lock)
{
    if (!canEngage(lock))
        return false;
    lock_ = lock;
    return true;
}

// 归还锁（验证版）── ① 宽松口径 lockMatches 校验（不查就绪——收尾清理也要能跑）；
// ② 委托无验证版。唯一调用方 = ~Locker（协程出口，此刻协程已被唤醒/取消——回调打进去
// 是 no-op：cancel_ 内的 finishAwait_ 槽一次性、finishRun 也一次性，双双打空）。
inline void DeviceBase::releaseLock(const DeviceLockPtr &lock) noexcept
{
    if (!lockMatches(lock))
        return;
    releaseLock();
}

// 归还锁（无验证版）── **核心与 finishRun 同构**（用户裁）：先 `exchange` 摘出（**摘出即
// 防重入**：二次进来打空、回调链里再回头调本口也 no-op），再叫锁自带的回调——协程据此
// 收掉它当前在等的那个 run（**盲调用**：本层不知道对面是谁，锁也不知道）。
// 空锁 / 锁已亡（协程先走）→ promote 得空 → 无人可通知，静默。
inline void DeviceBase::releaseLock() noexcept
{
    const auto lock = std::exchange(lock_, {}); // 摘出即防重入
    if (const auto p = lock.lock())
        p->notifyReleased(); // 锁 → cancel_ → finishAwait_ → 收协程当前的 run
}

// ============================================================
// Resumer / DoneFn — one-shot 恢复器 = **独苗闭包的始案**（2026-07-18 十七裁"罪在回调"；
// 载体机制十八裁泛化进 UniqueFn<Sig>，本名保留作词汇）
//
// 案情：恢复器闭包捕获续体 h、以 `exchange(h,{})` 兑现 one-shot——std::function 值语义流转
// 拷贝闭包即拷贝 one-shot 态，两份都被调即双 resume [UB]。看门狗换 RunState 载体（十六裁）
// 拷 onDone 正是案发点——彼时靠"摘槽仲裁保至多一份被调"的**推理**兜底（旧 rs 顶替离槽且
// 永无再入），靠推理不靠类型。用户裁两案：
//   ① h 作等待器静态变量——**否**：同类型等待器全局只许一个挂起，多卡协程扇出（规划中，
//     N 个 RunAwaiter<PcapDevice> 并发挂起）直接撞死；
//   ② **禁拷贝 + shared_ptr 递交**——是（DoneFn = shared_ptr<Resumer>）：新旧 RunState 共享
//     同一只闭包，exchange 那道门跨载体成立——双 resume 从"结构性不会发生"升格为"类型上
//     不可能发生"。空份额 = 裸路径无恢复器（判空归消费端 deliver——代客解引用禁令）。
// ============================================================
using Resumer = UniqueFn<void(FramePtr)>;

// ============================================================
// DeviceCore<HandleT, MetaT, RunT> — 设备模板层·下半：run 状态机件 + I/O 通路（垂直分工小分层；
// **RunT = 运行期参数类型**——2026-07-19 十九裁模板化，默认 QByteArray：基类对它**零消费**、
// 只住在 RunState 里"转一圈"交官邸 onRX，类型遂归官邸申告；**上交词汇不随斗形变**[二十裁]：
// 判齐口 onRX / DoneFn 载荷恒 FramePtr（QByteArray）——RunT 是官邸收集内政，管线词汇不动。
// 见 RunState::collector 注）
//
// 四十续（2026-07-15）看门狗内迁拆分：原 Device 一分为二——本类持 run 状态机（公开带锁两口
// start / finishRun(lock) + 私有 startRun / finishRun[取消口] + 原子槽 run_，判齐支的 CAS 摘槽
// 内联在 dispatch_ [worker]，递交在 RunState::deliver）与 I/O 通路（handle_ / dispatch_ / 官邸虚
// onRX——**返回 FramePtr 的判齐口，无 TX 口**：Device 层 RXRuling/TXRuling 已删，见 send/onRX 注）。
// 上半 Device<H,M> 补 runner（看门狗 QTimer + 主动知识 build 三口 + 两钩子实现）。
// **这俩类更像一个类**——继承只表达简单的垂直分工（小分
// 层），与 NVI 的大分层（跨模块契约）不同 [用户裁]；protected 即"层内私有"，NVI
// "protected 只放 const 数据"纪律于小分层内不适用（run_ 正是给上半裸读的）。
//
// ── 一次运行 = RunState{meta, one-shot 恢复器, 原始数据} 的原子槽 run_（载荷即状态位）──
//   **RunState 复辟**（2026-07-16）：2026-07-07 曾以"'meta + 回调'再包一层就是变相的 Task"
//   为由处决它，拆成 cachedMeta_ [原子] + onDone_ [仅主] 两份账。**两份账是错的**——"下架"
//   与"摘出 meta/恢复器"遂成两步：判齐支先 store({}) 下架、finishRun 再 promote 必摘空，
//   **consumeData 收 null meta，官邸首句判空即把每一帧都丢了**（真 bug，用户抓出）。今复
//   合为一，理由与当年不同：**不是要建模一个 Task，是要让状态的取放成为一次原子操作**
//   （用户令："想办法把 cachedMeta_ 和 onData 封装在一起"）。
//   · meta 以 **shared_ptr<const MetaT>** 接收、**以 shared 存入**（2026-07-17 用户裁：
//     "RunState 里的 MetaT 不能是弱引用"）——原 weak 的理由（"Awaiter 持股 = 存活信号，
//     亡则 promote 失败"）早已被自家不变量架空："rs 在则 meta 必在"[用户]，那条 promote 分支
//     根本走不到。**一条走不到的失败路径不配换来一个可空类型**：改 shared 后 dispatch_ /
//     finishRun 的 .lock() 与其判空全消失。（本层零主动知识：**命令下发整个在上半**——
//     基类不硬编码 onStart/onStop [用户]。）**收集/判齐是官邸虚 onRX 的职责**。
//   · 恢复器是 RunState 的另一元（随状态整体上架/摘出）——RunAwaiter 就地成形的类型擦除
//     lambda（捕获等待器与续体），自带 **one-shot 半程特效**：闭包内执行一次 h.resume 即
//     exchange 丢弃 h，幂等是闭包自身性质，不依赖调用方纪律（设备侧"清除原子槽"是第二道，
//     双保险）。恢复逻辑走不出机制层。
//   · **原始数据也是 RunState 的一元**（2026-07-17 用户裁："RunState 里没有原始数据……
//     如果让 worker 线程在其他地方存储的话，就会遇到状态同步问题"）——见 collector 注：
//     它同时**就是"该重来了"这个位**，故原 needInit 原子位与 onInit 虚口双双消亡。
//
// ── 线程纪律（严格遵守）──────────────────────────────
//   · 主线程函数 / 成员：仅主线程使用       — 标记 [主]
//   · worker 线程函数 / 成员：仅 worker 线程 — 标记 [worker]
//
// ── 线程通信非对称 ─────────────────────────────────────
//   worker → 主：invokeMethod（主是 Qt 事件循环，随便投）
//   主 → worker：atomic<RunStatePtr>（worker 是 pcap_loop / 阻塞 read / cv 等待，一律无事件
//                循环，只能靠原子上/下架改变流水线行为）
//   推论：**run_ 即状态**（空 = idle 丢包，非空 = 收集中——原"收集器即状态"的直接继任：
//        收集器对象亡后，状态载体回到 run 自身；而收集器本身如今又住回了 run 的载荷里
//        [见 RunState::collector]——"状态即数据"绕回原点，只是这次两者同住一个原子槽）。
//        worker 每包 load 出状态递官邸 onRX，shared 计数保活到本包处理完，喂入期主线程
//        换/清架不构成 UAF。代价 = 每包一次 load + refcount ±1（MSVC atomic<shared_ptr>
//        自旋锁），纳秒级——测不出（十六裁后**恰此一次**：collector 去原子化，热路径的
//        二级原子加载删——见 RunState::collector 注）。
//        **读与清除都是裸原子操作，worker 自己就能做**；但**递交只在主线程**（finishRun [主]）。
//
// ── 数据流（两态：run_ 空 = idle / 非空 = 收集中；本层 dispatch_ 即 handle_ 的 onData
//    [ctor 注入]——与 Handle::dispatch_ 同构，收到字节过官邸 onRX 政策）────────────────
//   主线程（上半 start 鉴权）→ startRun：**onPreStart（外围就位）→ RunState 原子上架**
//   worker 拿到包 → dispatch_ **读** run_（空 = idle 丢）→ 官邸虚 onRX(raw, rs) 判齐**返回 FramePtr**
//   （rs 里 meta 是判齐参照、collector 是它自己的料斗）：**null = 未齐**（继续收）；**非 null = 齐**
//   （官邸已就地 consume 投处理器，返回值即成品帧）→ **先 CAS 摘槽（清状态/exit）+ 抢到才把递交投回
//   主线程（Decode）**——次序即"先 exit 后 Decode"[用户]。（Device 层 onRX 已无 Reject/exit：
//   RXRuling 删，塌缩成一问一答的 FramePtr——见 onRX 注。）
//   收 run 的**仲裁（摘槽）**有两个写方，同在 atomic<shared_ptr> 那把自旋锁下互斥：
//     dispatch_ [worker] —— **CAS** 判齐当场摘：槽还是本 rs 才清、才递交，换人即作废
//     finishRun() [主]    —— **exchange** 无条件摘：取消 / 断联级联 / ~DeviceCore 兜底，交空成果
//   摘到手后**递交都在主线程** RunState::deliver → onPostStop（外围撤除）→ onDone（成果只交协程，
//   consume 官邸已自办）。看门狗到点**不收 run**——超时重发（换新 RunState 顶替、不 deliver
//   ——十六裁，见 Device::onWatchdogTimeout）
//
// ── 上抛通道 ─────────────────────────────
//   运行成果 → 走 one-shot 恢复器：Awaiter 提交时随 RunState 整体上架，摘槽（judge 的 CAS 或
//   取消的 exchange）后由 RunState::deliver 递交——恢复器向等待器提交数据并恢复协程（用一次即丢弃续体）。
//   （瞬时断联仍对上透明：Session 断线重连内政化、不发 connectionChanged——数据断流卡
//   在重连的在飞 run 由看门狗超时兜底取消。**主动断开**则由上半 Device 监听 handle 的
//   connectionChanged(false) 级联收 run + 清锁 [用户裁，见 Device::onConnectionChanged]。）
//
// ── 基类虚钩子 ──：实现 DeviceBase 的私有虚 onPreLock（→ handle_.isOpen，层级不变量：
//   上级加锁判下级就绪）。本层仍是抽象件（onPreStart / onRX 纯虚）——上下半合体才是完整设备。
// ============================================================
template <typename HandleT, typename MetaT, typename RunT = QByteArray>
class DeviceCore : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using MetaType = MetaT; // 给 RunAwaiter / 上半反查运行参数类型（一次运行的唯一事实源）
    // 恢复器**份额**（2026-07-18 十七裁：DoneFn 从 std::function 改 **shared_ptr<Resumer>**——
    // 独苗闭包禁拷贝、指针递交，见 Resumer 注）：帧进、协程醒。载荷 FramePtr（shared<const>）：
    // 官邸 onRX 判齐成品上抬，**只交协程**（官邸自家的处理/保存管线已在 onRX 就地投，不经本
    // 通道）。调用交空帧 = 取消/断联/超时；**份额为空 = 裸路径无恢复器**（deliver 判）。
    using DoneFn = std::shared_ptr<Resumer>;

    explicit DeviceCore(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, dispatch_)
    {
        // 正常断开级联（用户裁：正常断开 Device 必清 run + 锁）：监听 handle 的
        // connectionChanged(false)——**只在主动断开/析构时发**（瞬时掉线由 Handle 内部静默
        // 重连、不发 false，对上透明对瞬时掉线仍成立；数据断流卡在重连由看门狗兜底，两者
        // 互补）。虚派发信号，具体 HandleT moc 兑现；AutoConnection worker→主自动 queued，
        // 槽落主线程碰状态机/锁安全。PMF + receiver=this：this 亡连接亡。
        QObject::connect(&handle_, &HandleT::connectionChanged, this, &DeviceCore::onConnectionChanged);
    }

    // 析构纪律：**run 态兜底就在本层**（用户裁：~Device 里那两行各归其位——锁归
    // ~DeviceBase[无虚调用，锁是它的成员]，收 run 归本层[finishRun 是本层的口]）。收 run 时
    // 连接仍在架，onPostStop 的停机命令**理论上**发得出去；但那时上半与官邸都已半毁，
    // onPostStop 虚调用退化空体，**实际发不出**（已记账，见 onPostStop 注）。
    //
    // **原 handle_.stop() 已删**（2026-07-17 用户裁："人家 handle 注销时会自己 stop 的，
    // 不应该由我们来替他做……**组合情况下不合适这样越界操作**"——具体 HandleT 的析构纪律
    // 就是 stop()，且那才是"对象完整期 join"的正确点位；本层替它做既越界又无效：本函数体
    // 已在派生类销毁之后，`onRX` 早已退化成纯虚，这一行护不住任何东西）。
    // **代价已由成员声明序结构性补上**：handle_ **声明在最后** ⇒ 销毁在最先 ⇒ ~HandleT 的
    // stop() 先 join，run_ / dispatch_ 才随后亡——原先 run_ 声明在 handle_ 之后（销毁反而
    // 更早），删掉这一行就会露出"worker 还在跑而 run_ 已亡"的 UAF 窗口。见成员声明序注。
    ~DeviceCore() override { finishRun(); }

    // （**Handle 出借口 handle() 已整个删除**——2026-07-17 用户裁：UI 的 connectionChanged 接线
    //   随多设备 UI 重做一并删（见 DAQDock/GMBDock），官邸直发口改走本层 send，`handle()` 遂
    //   **零消费者**。它本是"Device 层转发信号处决"留下的临时通路，那三处 UI 一旦不再直连
    //   Handle 信号，通路就没有存在理由——**处决转发时收下的红利，随着最后一个借用点消失，
    //   连同它一起清账**。外部触达 Handle 只剩下方 open/close 代理与本层 send。）

    // Handle 连断代理（"目前的架构已经很科学了，容许出现 Device 给 Handle 的代理"[用户]）：
    // UI 连接按钮 → open(联合参数)、断开按钮 → close()——与谓词 onPreLock（→ handle.isOpen）
    // 同族词汇，避开本层运行语义的 start/finishRun。返回值 = Handle::start 门卫的诚实反馈
    // （连接结果本身经 Handle 转发信号异步回报 UI）。
    bool open(const ParamType &params) { return handle_.start(params); }
    void close() { handle_.stop(); }

    // [主] 单帧 TX：**直转 handle_.send**（2026-07-17 用户裁："把 Device 层的……TXRuling 删了"）。
    // 原来这层有个 onTX 裁决（应用层信封 Encode/Drop），但**三官邸一个都没 override**——它们自发
    // 自成的报文本就是成品，应用层信封无处可加。空政策口白占一层，删。传输信封（以太/UDP/
    // Pelco-D）在 Handle 自己的 onTX 里加，本层只管把命令递下去。
    // 消费者 = 上半 Device 的两钩子（启动/停机命令）+ 官邸的 send*/sendParams 直发口。
    // （handle() 删除后，本 send 与下方 open/close 是官邸/UI 触达 Handle 的唯二通路。）
    bool send(const QByteArray &command) const { return handle_.send(command); }

    // [主] 命令组连发（连发语义只在顶层立口 [三十九续："底层提供连发，上级就要逐一支
    // 持"]）：逐帧下行、短路失败。消费者 = 上半 Device 的两钩子
    // （onPreStart 发 buildStartCommands / onPostStop 发 buildStopCommand）。
    // **空表恒真、零发送**（二十五裁核账）：for 对空表零次循环——"无命令"（如 Hfnl 无停机协议
    // 的默认空 buildStopCommand）结构性不产生任何下行：Device 不必判空、onTX 根本见不到，
    // 循环形状即门。表内若真混入**空词**（≠空表），那是官邸词表 bug——由 Handle::onTX 的词长
    // 裁决兜（Serial CommandSize 判 Drop 报败），不归本口代判。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!send(cmd))
                return false;
        return true;
    }

    // ── 带锁校验的两口（用户裁："带锁检验的 start 函数也放 Core，放这儿[Device]没意义，
    //    同样，再来一个带锁检验的 finishRun"）：**对称**——持锁者开 run、持锁者收 run。
    //    锁谓词与 lock_ 在 DeviceBase 私有，本层经 friend 白名单够到（上半 Device 遂完全
    //    不碰锁，只管看门狗与命令）。──

    // [主] 下发运行（四口之 start——"Device 连接" = 一次 run 的存续）。严格口径：canEngage
    // （lockMatches + onPreLock [下级就绪]；lock 为空即裸路径）。**启动命令与看门狗都
    // 不在此**——它们随 startRun 的 onPreStart 落到上半（"基于此参数的采集即将入站开采"）。
    [[nodiscard]] bool start(std::shared_ptr<const MetaT> meta, DoneFn onDone, const DeviceLockPtr &lock)
    {
        if (!canEngage(lock))
            return false;
        return startRun(std::move(meta), std::move(onDone));
    }

    // [主] 收 run（**带锁校验版**，与上方 start 对称）：宽松口径 lockMatches（不查就绪——
    // 收尾也要能跑）。空闲时任何锁都过 → no-op，无害。
    void finishRun(const DeviceLockPtr &lock)
    {
        if (!lockMatches(lock))
            return;
        finishRun();
    }

protected:
    // ══ [主] run 的**外围钩子**（原 runChanged 虚信号——**降格为普通虚函数**：没有消费者，
    //    不必背 moc 那套 [用户裁]。连带解掉一个死结：虚信号的最终覆写是官邸的 moc 发射体，
    //    **中间层根本 hook 不上**；普通虚函数则谁都能覆写——下一级派生类正需要它）══
    //
    // **两口对称地包住 run 的存活期**（用户裁：原 runChanged"一前一后不对称，这绝对有问题"）：
    //     onPreStart —— run_ **上架之前**调：此刻 run 尚未开始
    //     onPostStop —— run_ **下架之后**调：此刻 run 已经结束
    //   即 **钩子的窗口严格包含 run 的窗口**：外围先就位、后撤除，中间没有"run 活着而外围
    //   还没备好"的缝。原形态（true 在 store 之后、false 在清槽之后）看着都是"槽变完再发"，
    //   实则两边都落在 run 窗口**之内**——那才是不对称的由来。
    //
    // **为何不合成一个 f(bool)**（用户："当然还是用一个函数+bool来表示更简便，如果能找到名字
    //   来形容的话"——没找到更准的）：两条边的**时态不同**——true 边是"即将开始"（未来）、
    //   false 边是"已经停止"（过去）。一个 bool 只说得清"哪一边"，说不清这个时态差；而时态差
    //   恰恰**就是"窗口包含 run"这条性质本身**。名字里写着时态，性质才看得见。
    //
    // **两口纯虚性不对称，理由在析构**：
    //   · onPreStart **纯虚**（2026-07-17 用户裁："onPreStart 是纯虚函数，强制要求实现"）——
    //     它只从 startRun / 重发调用，**永远够不到析构期**，故可以强制；
    //   · onPostStop **非纯虚、默认空体**——~DeviceCore 兜底会调 finishRun → 本口，那时上半
    //     与官邸都已半毁，纯虚在此 = **purecall 崩溃**（与原 buildStopCommand"在此会退化到
    //     默认空"同一判例）。
    //   形制不齐恰是语义诚实：**能否强制由调用点定，不由整齐定**（同 Handle 四原语判例）。
    //
    // **消费者 = 上半 Device**（本层**不硬编码**启动/停机命令："我们不打算在 DeviceBase 层
    //   提供 onStart 和 onStop 的直接实现，这是一种硬编码"[用户]）：它用这两口发启动/停机
    //   命令 + 起停看门狗，数据从形参 meta 里取。
    // **onPreStart 返回"备好了没"**（用户裁）：上半在此发启动命令——**发不出去基本就是设备
    //   没连接**，返 false 即 startRun 不上架。这把"设备是否打开"从**代码检查**变成了**执行
    //   依赖**（startRun 原先那道 handle_.isOpen() 遂删——它问的那个问题，发送本身会答）。
    //   也给"onPreStart 必须先于上架"补了个硬理由：**上架依赖它成功**，不再只是对称。
    //
    // **形参收 `std::shared_ptr<const MetaT>`**（2026-07-18 全栈裁"调用点不替下游解引用"翻案
    //   2026-07-17 的 `const MetaT&`）：startRun / deliver / 看门狗三处调用点不再 `*meta` 替本口
    //   解引用，传 meta 原物下来。**onPreStart 亦不解引用**——把 meta 原物再透传给 build 二口
    //   （buildStartCommands / expectedDurationMs 亦已收窄成 shared_ptr [全栈裁补]，真用 meta 字段的
    //   自解 `meta->`）。判空**不跟着挪**：meta 由 startRun 门卫 / RunState 构造期不变量担保非空，
    //   本口零判空（给必非空的东西加判空 = 把 bug 藏进 else 支 [十二裁修正案 ③]）。onPostStop 压根
    //   不看 meta（形参纯形制）。
    [[nodiscard]] virtual bool onPreStart(std::shared_ptr<const MetaT> meta) = 0;
    virtual void onPostStop(std::shared_ptr<const MetaT> /*meta*/) {}

    // ══ run 状态机碎片（四十续："startRun / clearRun / finishRun 拆分放进 protected
    // 域，继承类通过这些碎片重新实现"——供上半 Device 组装，protected 即层内私有）══

    // 一次 run 的状态**一体**（用户令："想办法把 cachedMeta_ 和 onData 封装在一起"）：
    //   原子槽的载荷。**为何合体（真 bug 的根治）**：原先 cachedMeta_ [原子] 与 onDone_
    //   [仅主] 是两份账，"下架"与"摘出 meta/恢复器"遂成两步——判齐支先 store({}) 再 hop，
    //   finishRun 里的 promote 必然摘空 → **consumeData 的 meta 恒为 null，官邸首句判空即
    //   把每一帧都静默丢掉，整条处理/落盘管线根本不响**（2026-07-16 用户抓出）。合体后
    //   摘出 = 一次 exchange，meta 随状态过江，这个洞结构性消失。
    // **三元一体**：meta（这次 run 是什么）+ onDone（做完了交给谁）+ collector（收到哪儿了）
    //   ——一次 run 的全部状态，取放都是一次原子操作。**递交也归它自己**（见 deliver）。
    // **三员定型（2026-07-18 十六裁）**：采集参数/回调 **const**（构造即终身——并发读安全的
    //   编译期担保）、结果 collector **[仅 worker] 普通成员**（对仗 Handle 侧 conn 的三类定型：
    //   那边运行态 [arp] 双线程写只能原子，这边收归 worker 独占遂连原子都省——"谁的线程谁的账"；
    //   十九裁再进一步：**类型也归官邸**——RunT 模板参数，运行期参数不总是原子智能指针，跨线程
    //   才原子、worker 独占则值语义即可）。
    struct RunState
    {
        RunState(std::shared_ptr<const MetaT> m, DoneFn d) : meta(std::move(m)), onDone(std::move(d)) {}

        // 判齐参照 + 交付出处。**shared 不 weak**（2026-07-17 用户裁："RunState 里的 MetaT
        //   不能是弱引用"）——原 weak 的理由是"Awaiter 持唯一 shared，亡则 promote 失败即静默
        //   丢弃"，但自家不变量早把那条路堵死了（"不存在 rs 或者 meta 死了的情况"[用户]：
        //   DeviceCoro 的 cancel-before-destroy 铁律 ⇒ 协程销毁前必先收 run 摘空槽 ⇒ Awaiter
        //   亡时槽早已空）。**一条走不到的失败路径不配换来一个可空类型**。
        // **非空 = 构造期不变量**（startRun 的门卫判过才构造）：读它的人零判空。
        const std::shared_ptr<const MetaT> meta;
        // one-shot 恢复器**份额**（十七裁：闭包本体是独苗 Resumer——看门狗换载体拷的是份额、
        // 不是闭包，exchange 那道 one-shot 门跨载体唯一）。const = 份额不换手；闭包内 one-shot
        // 态自变是恢复器本性，不违"回调 const"分类。
        const DoneFn onDone;
        // [仅 worker] **本 run 的运行期参数（原始数据料斗），同时就是"该重来了"这个位**
        //   （2026-07-17 入住 RunState："worker 在其他地方存储就会遇到状态同步问题……数据自身
        //   代表着 needInit 语义"；2026-07-18 十六裁**去原子化**——主线程不碰 [仅 worker] 的账，
        //   热路径免二级原子加载；2026-07-19 十九裁**类型模板化 `RunT`**：基类对它**零消费**——
        //   "最多转一圈交给 onRX，甚至不直接交，而是交 RunState"[用户]，类型遂归官邸申告。
        //   [仅 worker] 线程安全已定 ⇒ **值语义可行**：默认 QByteArray（Hfnl 直用——shared 壳
        //   免，判齐时 move 掏斗上抬 FramePtr）；国耀常发流采集卡到站若需**双缓存**，自带 RunT
        //   即可；Sqaf 不碰它，默认空斗零成本）。**RunT 契约 = 默认构造即空斗**（NSDMI
        //   值初始化，新 run / 看门狗新载体皆天生空）：
        //   · **空 = 该重来**：斗的"空判"与初始化全归官邸（基类不认识 RunT 的空）——写数据与
        //     置位仍是同一个动作，不需要第二个变量去记它。
        //   · **上交词汇不随斗形变**[二十裁用户定]：无论 RunT 长什么样（值斗/双缓存/任意），
        //     判齐上交的成品恒为 FramePtr（QByteArray）——斗形是官邸收集内政，管线/协程词汇
        //     (FramePtr, Meta) 恒定。
        //   · **看门狗不动它**：重发 = 换整个 RunState（新斗天生空，CAS 顶替进 run_——见
        //     Device::onWatchdogTimeout）。在飞旧 rs 由 refcount 续命、往旧斗攒完也无妨：判齐支
        //     CAS(旧 rs) 必失败，成果作废丢弃 [十六裁权衡]。
        //   这是 needInit 原子位的继任：**状态即数据**，一样东西记一件事。
        RunT collector{};

        // [主] **递交本次 run 的成果——写进 RunState 自己**（2026-07-17 用户裁："我发现 deliver
        //   可以写进 RunState 里"）：递交本就是拿本 run 的两样东西做两件事——`onPostStop(meta)`
        //   外围撤除、`(*onDone)(result)` 交成果——两样都是 rs 的私产，"rs 递交 rs 自己"比让外面
        //   的 DeviceCore 拿着 rs 递交它更贴。前提是**槽已被摘出**（本口不碰槽，摘槽是调用方的
        //   仲裁动作：worker 的 CAS 或主线程的 exchange）。
        //   · dev 形参只为 onPostStop 那一次虚派发（RunState 不留设备回指针——不结循环账）；
        //     RunState 是 DeviceCore 的嵌套私有类，够得到它 protected 的 onPostStop。
        //   · **次序即语义**：先 onPostStop（run 已死，外围才撤——窗口包含性）、再 onDone
        //     （外围撤在 resume 之前：停机命令要赶在协程可能立刻 co_await 新 run 之前）。
        //   · onDone one-shot：谁重复调都幂等（第二道保险，第一道是调用方摘槽那一下；十七裁
        //     后此门**跨载体成立**——新旧 RunState 共享同一只独苗闭包，exchange 位仅一份）。
        //   · 传 `meta` 原物：**本 rs 不 `*meta` 替 onPostStop 解引用**（2026-07-18 全栈裁"调用点
        //     不替下游解引用"）——onPostStop 收 shared_ptr、压根不看它（撤除只停表 + 发停机命令）。
        void deliver(DeviceCore *dev, FramePtr result) const
        {
            dev->onPostStop(meta);
            if (onDone)
                (*onDone)(result); // 判空 + 解引用皆归本消费端（空份额 = 裸路径无恢复器）
        }
    };
    using RunStatePtr = std::shared_ptr<RunState>;

    // （startRun / finishRun[取消口] 已随原 TODO 降入 private——"不带锁的版本进 private"[用户]；
    //   deliver 已随用户裁**移进 RunState**、CAS 版 finishRun 已随用户裁**内联进 dispatch_ [worker]**；
    //   本域只剩上半真正要裸读的那三样：RunState / RunStatePtr / run_。）

    // [跨线程：原子] run 状态槽兼状态机（空 = idle / 非空 = 收集中——原 cachedMeta_ 原子槽
    // 与 onDone_ 单槽**合一** [用户令]，载荷见 RunState）：**本槽即唯一的一份账**。写方四个动作：
    //   · startRun `store` 上架 [主]（onPreStart 之后）；
    //   · finishRun() `exchange({})` 无条件摘出当前的 [主]（取消 / 断联 / 析构）；
    //   · dispatch_ Decode `compare_exchange_strong` 有条件摘出**指定的那一个** [**worker**]
    //     （判齐当场，不是本 rs 就跳过——CAS-in-worker，用户裁）；
    //   · onWatchdogTimeout `compare_exchange_strong` 有条件**顶替**指定的那一个 [主]（超时重发
    //     换新 RunState 载体——十六裁：collector 去原子化后主线程不碰斗，改换整只载体）。
    // **写方跨两条线程**（原"写权全在主线程"作废）——但四者同在 atomic<shared_ptr> 的那把自旋锁
    // 下互斥，**一份账、一个仲裁点**：one-shot 由"谁先把它摘空"天然定夺（取消 exchange / 判齐
    // CAS / 重发顶替 CAS 谁先谁赢，都是这把锁说了算）。dispatch_ 入口的那次 `load` 只为取 rs 喂
    // onRX，不是仲裁。
    // **protected 而非 private**（用户裁："currentMeta 删了，只有一个人用到它，而且**读取 Meta
    // 是敏感操作，裸读取，如果有风险能直接看出来**"）：原先包一层 currentMeta() 皮，反而**把
    // 危险藏了起来**——调用点写着 `currentMeta()`，看不出这是一次跨线程原子读；写成
    // `run_.load()`，风险就在字面上。**皮不该用来盖住风险，只该用来盖住噪音。**
    // 消费者 = 上半 Device::onWatchdogTimeout（重发要 meta + 要判"run 还在不在" + 要换载体
    // [CAS 顶替]——原 requestInit 也一并删了，同理由：一个消费者，无需封装）。
    // MSVC atomic<shared_ptr> 自旋锁实现（非 lock-free），每包一次 load + refcount ±1，
    // 纳秒级——测不出。
    std::atomic<RunStatePtr> run_;

private:
    // 层级不变量的落地（DeviceBase 私有虚——覆写私有虚合法，锁骨架经此够到模板层）：
    // 加锁的前提是 Handle 已激活。对仗下方 onPreStart（run 的前置钩子）。
    [[nodiscard]] bool onPreLock() const noexcept override { return handle_.isOpen(); }

    // （原 `void stop() noexcept override { finishRun(); }` 已随 DeviceBase 的公开纯虚 stop
    //   一并删除——它存在的唯一理由是给协程一个多态入口，而协程如今握的是闭包。见 DeviceBase 类注。）

    // ══ run 状态机（原"protected 碎片供上半组装"的形制已消亡：上半 Device 是 runner，只经
    //    两钩子挂上去 + 裸读 run_，一个碎片都不调 ⇒ 全部降私有）══

    // [主] 启动一次 run。同一时刻只有一个 run 在飞（单调度）——正在飞时调，旧 run 被静默顶替
    // （旧料斗随旧 RunState 一起亡：**收集器住在 run 里**，换 run 即换斗，没有"谁去清残留"这个问题）。
    // 两个动作，次序即语义：**先 onPreStart（外围就位）、后原子上架（run 才算活）**——钩子
    // 窗口包住 run 窗口；且**上架依赖 onPreStart 成功**（它返 false 就不上架）。
    // **原那道 handle_.isOpen() 已删**（用户裁）：设备没打开的表现就是 onPreStart 里的命令
    // 发不出去 → 返 false → 不上架——**代码检查变成执行依赖**。（start 的 canEngage 里那道
    // onPreLock 仍在，本层这道本就是第二道。）
    // **本口是 meta 的持有者**（形参按值收）：门卫判空之后传 `meta` 原物给 onPreStart（不 `*meta`
    // ——2026-07-18 全栈裁"调用点不替下游解引用"；解引用一路透传到真用 meta 字段的 build 口官邸，
    // 本处 / onPreStart 皆零解引用）。
    // 顺带记账："发出"早于"上架"——从 send 返回到 store 之间设备若已回包，会被 dispatch_ 的
    // idle 门丢掉。窗口 = 纳秒级（设备响应至少一个往返），实际不可达；换来的是"外围先就位"
    // 这条结构性质。
    [[nodiscard]] bool startRun(std::shared_ptr<const MetaT> meta, DoneFn onDone)
    {
        if (!meta)
        {
            statusBar_.showMessage("运行参数为空，无法启动");
            return false;
        }
        if (!onPreStart(meta)) // 上架**之前**：外围先就位；备不起来（≈设备没连接）就不上架
            return false;
        run_.store(std::make_shared<RunState>(std::move(meta), std::move(onDone)));
        return true;
    }

    // ══ 收 run —— **仲裁（摘槽）与递交（deliver）分家**（2026-07-17 用户裁：判齐支"直接 run_.
    //    比较并交换，如果交换通过，则 invokeMethod{deliver}……那个多余的 finishRun 可以删了，
    //    deliver 也可以删了，此外我发现 deliver 可以写进 RunState 里"）══
    //
    // **判齐支的真 bug（用户抓出）**：判齐在 [worker] 的 T 时刻定案，若把摘槽也推到 [主] 的 T+δ
    //   （跨线程投递之后）才做，摘出的未必还是 T 那个 run。两难：选晚期→数据不匹配、选早期→取消
    //   被吞。正解"**比较新旧，相同则清空，不同则跳过**"[用户] = `compare_exchange_strong`——**它
    //   是原子的**（用户一度以为不是、想退到近似解 clear+早期版本；不必将就）。C++20 的
    //   `std::atomic<shared_ptr<T>>` 自带 CAS，MSVC 与 load/store/exchange 同一把自旋锁兑现。
    //
    // **关键升级：CAS 就地在 [worker] 做，不推给主线程**（用户裁）。"仲裁"遂发生在判齐当场 T：
    //   · CAS 成功 = 本 worker 抢到这次 run 的收尾权，**槽在 T 就清空**——下一包 load 到空即 idle
    //     丢，"T→T+δ 之间 run 仍受喂"那个窗口**彻底没了**（我上一版把 CAS 放主线程才留了那窗口，
    //     是退了一步）；随后只把**递交**（onPostStop + onDone，都要主线程）invokeMethod 过去。
    //   · CAS 失败 = 期间被取消/顶替（主线程 exchange 抢先）→ 本次成果作废，worker 直接丢。
    //   · **worker 遂成 run_ 的第二个写方**（原"写权全在主线程"作废）——写的是 CAS，与主线程的
    //     exchange/store 同在那把自旋锁下互斥，一份账、一个仲裁点不变。
    //   · **取消 vs 判齐谁先谁赢**由这把锁定夺：主线程 exchange 先到→槽空→worker CAS 失败（成果
    //     作废、已交 null）；worker CAS 先到→槽空→主线程 exchange 摘空 no-op（判齐已赢，稍后
    //     deliver 交成果）。**判齐在 T 就落定，晚到的取消是真的晚了**——语义正确。
    //   · **ABA 不可能**：投递闭包按值捕 rs，那份 refcount 让旧 RunState 地址活着、新的没法复用它。
    //   曾试 BlockingQueuedConnection 逼主线程立刻清 → **硬死锁**：worker 阻塞等主，而主线程若正在
    //   handle_.stop() 的 QThread::wait() 里不泵事件 → 互等挂死。CAS-in-worker 一并绕过了它。
    //
    // 于是**原 CAS 版 finishRun(rs,result) 删**（CAS 内联进 dispatch_）、**DeviceCore::deliver 删**
    // （移进 RunState::deliver——"递交本就是拿本 run 的两样私产做两件事"[见其注]）。这里只剩
    // **取消口**一个 finishRun。看门狗到点不进它——改作**超时重发**，run 不收。

    // [主] 收**当前那一次** run —— 取消 / 断联级联 / ~DeviceCore 兜底：不问是哪一个，摘到谁收谁，
    //   一律交空成果（**exchange 无条件摘**，对仗判齐支 dispatch_ 里的 CAS 有条件摘：取消不挑
    //   run，判齐挑）。摘到空 = 没 run 可收（空闲 / 二次收尾 / 已被判齐支的 CAS 抢先）：全程 no-op。
    //   **不带 result 形参**：唯一带成果的收尾是判齐支（走 rs->deliver），本口只交 null ⇒ 原先
    //   `finishRun(FramePtr = nullptr)` 的默认实参连同 `finishRun(nullptr)` 的重载歧义脚枪一并消失。
    //   （原 CAS 版 finishRun(rs,result) 已删——CAS 内联进了 dispatch_ [worker]；原 DeviceCore::
    //   deliver 已删——移进了 RunState::deliver。这里遂只剩取消口一个 finishRun。）
    void finishRun()
    {
        if (const RunStatePtr rs = run_.exchange({}))
            rs->deliver(this, nullptr); // 摘到了才递交（rs 递交它自己，见 RunState::deliver）
    }

    // ══ 协议决策层（RX 一口，私有纯虚——官邸的判齐实现面：懂协议、收集/判齐。**TX 那口没了**
    //    ——见上方 send 注：Device 层没有应用层信封可加，onTX/TXRuling 删）══
    //
    // [worker] **RX 判齐口——返回 FramePtr**（2026-07-17 用户裁："把 Device 层的 RX 和 TXRuling
    //   删了，**实际上 bool 就能表达 collector 语义**"）。Device 层的裁决其实只有一问一答：**齐了没**。
    //   Handle 层那套 RXRuling（Decode/Reject/Drop + exit）在这层是牛刀——三官邸从没用过 Reject/
    //   exit，Decode 又永远绑定"收 run"（judge 完这次 run 就该结束——见 dispatch_ 注的"先 exit
    //   后 Decode"）。"有 Decode 但不 exit"（判齐一帧却继续跑）那个唯一用例是连续采集测试，如今
    //   测试走协程 `while` 循环、每帧各是一次 run，遂不需要。于是裁决塌缩成一个"齐/未齐"信号。
    //   · **返回值即那个 bool，且顺手把成品捎出来**：`null` = 未齐（继续收）；**非 null = 齐**，
    //     返回的就是成品帧。**为何返 FramePtr 而非光 bool**：当年是防看门狗 store(nullptr) 恰在
    //     判齐边界把斗清了、dispatch 二次读斗误报失败（真窗口）；十六裁后看门狗不碰斗（重发 =
    //     换 rs 载体），那个窗口的对手消失——但**成品当场攥在手里、不经中转**依旧是更直的通路，
    //     形制不回退。
    // **形参收整个 rs**（用户裁："onRX 直接传 rs，它要访问数据"）：判齐参照 `rs->meta` + 料斗
    //   `rs->collector`（跨包累积的官邸用，如 Hfnl；一次成形的官邸不碰它，如 Sqaf）都在其身。
    //   **收 `RunStatePtr` 而非 `RunState&`**（2026-07-18 全栈裁"调用点不替下游解引用"翻案此前的
    //   `RunState&`）：dispatch_ 不再 `*rs` 替官邸解引用，传 rs 原物；官邸解自己的 `rs->`、**不重复
    //   判空**——rs 由 dispatch_ 的 idle 门 + RunState 构造期不变量担保非空（挪的是解引用不是判空）。
    [[nodiscard]] virtual FramePtr onRX(const QByteArray &raw, RunStatePtr rs) = 0;

    // （原 [主] 数据链路钩子 consumeData 已删——"consume 其实没那么必要，其实可以由 onRX
    //   来完成，子类判断数据已经收集完成，自己就已经可以着手 consume 了"[用户]：判齐当场
    //   官邸手里既有帧也有 meta，无须再让机制层跳回主线程转交一次。前提"每次都要传 meta 到
    //   onRX"本就不是代价——dispatch_ 每包必读 run_ 判有无 run 在飞，顺手就传。）
    // （原 [worker] 私有虚 onInit 已删——2026-07-17 用户裁："onInit 删，`if (rs->needInit.
    //   exchange(false))` 这个检查**让具体子类去做，我们无需操心**"。收集器住进 RunState 之后，
    //   "该重来了"就是"料斗是空的"，官邸自己 load 一眼即知，不需要基类替它 exchange、更不需要
    //   一个专门的虚口来通知它。**一件事一处表达。**）

    // [主] 正常断开级联槽（用户裁：正常断开 Device 必清 run + 锁——锁与采集本是语义独立
    //   的两个状态，唯一的依赖就在这条断开路径上；接线在本层 ctor）：
    //   ① 收 run = finishRun()（一次 exchange 摘出即递交空成果；空闲即 no-op）；
    //   ② 扔锁 = releaseLock()（无验证版：摘出 + **经锁的回调通知协程**——它据此收掉自己
    //      当前在等的那个 run，**哪怕那 run 在别的设备上**［取消桥的新形态，见 DeviceLock 注］）。
    //   两步皆幂等——"有就清、没有即 no-op"内建在幂等里，不必显式判有无。
    //   connected==true 不动作（Device 不自启 run）。仅主动断开/析构触发（见 ctor connect 注）。
    void onConnectionChanged(bool connected)
    {
        if (connected)
            return;
        finishRun();
        this->releaseLock();
    }

    // [worker] 裁决派发**闭包本体**（对仗 Handle::dispatch_——每层的字节入口都是成员闭包，
    //   注入下层当其 onData：本闭包即 handle_ 的 onData [ctor 注入]，Handle 的 Decode 产物
    //   直落于此）。**Device 层塌缩成一问一答**（RXRuling 已删，见 onRX 注）：读 run_、喂 onRX、
    //   看返回的 FramePtr——
    //   · **null（未齐）**：继续收，什么都不做（官邸自己往 rs.collector 里攒）；
    //   · **非 null（齐）**：这次 run 结束。**先 exit 后 Decode**（用户裁"先 exit 清状态，然后
    //     Decode"）——先 CAS 摘槽（清状态），抢到才把递交投主线程（Decode）：
    //       · CAS 摘槽 = 判齐当场 T 就把 run_ 清了，后续包 load 到空即丢——"喂进已判齐 run"的窗口
    //         没了；且这一步就是用户要的"exit"，它天然排在 deliver 之前。
    //       · CAS 失败 = 被取消/顶替抢先（主线程 exchange 先到）→ 成果作废，直接丢。
    //       · **成品是 onRX 的返回值**，不回头再读 rs.collector（十六裁后斗是 [仅 worker] 普通
    //         成员、二次读也无险，但当场在手更直——见 onRX 注）。
    //   取消与本包判齐赛跑：**worker 的 CAS ⟷ 主线程的 exchange**，同在 atomic<shared_ptr> 那把
    //   自旋锁下互斥——谁先摘空谁赢，一份账、一个仲裁点（见收 run 段的注）。
    //   （原 Reject / exit 两支已随 RXRuling 删——Device 层从没有官邸产出它们：Reject 是 Handle
    //    层 ARP 的活，exit 的"判齐即收 run"已并进上面这一条 [Decode 永远绑 exit]。）
    //   **声明必须先于 handle_**（成员按声明序初始化，ctor 把本闭包转交 Handle 当 onData）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        const RunStatePtr rs = run_.load(); // 读（拿 rs 喂 onRX；仲裁在下方 CAS）
        if (!rs)
            return; // **判 rs = 问"有无任务在飞"、非防错**（rs 真能空 = idle 无 run；≠ Handle::dispatch_
                    // 的 conn 因果必非空故不判 [2026-07-18 用户裁]）：空即 idle 丢包
        const FramePtr frame = onRX(raw, rs); // rs 原物交下去（不 *rs——调用点零解引用）；null=未齐 / 非null=齐
        if (!frame)
            return;                        // 未齐：继续收
        // 齐：先 CAS 摘槽（"exit / 清状态"），抢到才递交（"Decode"）——次序即用户要的"先 exit 后 Decode"
        RunStatePtr expected = rs; // 失败会被改写成槽现值——不用，丢弃
        if (!run_.compare_exchange_strong(expected, {}))
            return;                        // 抢输（取消/顶替先到）：成果作废
        QMetaObject::invokeMethod(
            this, [this, rs, frame] { rs->deliver(this, frame); }, // 成品攥在返回值里，看门狗清不掉
            Qt::QueuedConnection);
    };

    // **必须是本类最后一个成员**（销毁序即停机序）：~HandleT 自己会 stop()（join worker），
    // 而**成员按声明逆序销毁** ⇒ 声明在最后 = 第一个亡 = worker 先 join 掉，随后 run_ /
    // dispatch_ 才亡。原先 run_ 声明在它之后（即销毁在它之前），全靠 ~DeviceCore 手动补一句
    // handle_.stop() 顶着；那句已随"不应该由我们来替他做……组合情况下不合适这样越界操作"
    // [用户裁] 删除，**这条声明序就是它留下的那个位置的结构性替代**——挪动本成员即重开
    // "worker 还在跑而 run_ 已亡"的 UAF 窗口。
    // （dispatch_ 反过来必须声明在本成员**之前**：ctor 要把它转交 Handle 当 onData。两条约束
    //   一夹，本成员的位置就唯一了。）
    HandleT handle_;
};

// ============================================================
// Device<HandleT, MetaT, RunT> — 设备模板层·上半 = **runner**：命令下发 + 看门狗 + 主动知识
// （RunT 十九裁随下半增列——本层同样零消费，纯透传给 Core；默认 QByteArray）
// （族根名义所在——别名 SerialDevice/PcapDevice 与官邸继承面皆指本类）
//
// "DeviceCore 的后面可以继承一个类，这个类专门负责**发送运行和停止命令**，并且负责
// **看门狗**"[用户]——就是本类，不必新增一级，narrow 现有的即可。本层**无自有状态机**
// （run_ 在下半；本层只裸读它），全部动作经下半的两个钩子挂上去：
//   onPreStart(meta) —— run 即将开始：发 buildStartCommands + 起表；返 false 即下半不上架
//   onPostStop(meta) —— run 已经结束：停表 + 发 buildStopCommand
//   onWatchdogTimeout —— 到点 = **重发**，不是失败（不 deliver，同 meta 换新 RunState 载体
//                        继续跑——十六裁）
// **表的起停全在那两口里** ⇒ 收 run 的 finishRun 不必是虚函数（用户所愿由此成立）；
// 超时/判齐/取消/断联/析构任一路径收 run 都必过 onPostStop 停表，迟到 fire 结构不可能。
// 与下半 DeviceCore 更像一个类（垂直分工小分层）。
// ============================================================
template <typename HandleT, typename MetaT, typename RunT = QByteArray>
class Device : public DeviceCore<HandleT, MetaT, RunT>
{
public:
    using Core = DeviceCore<HandleT, MetaT, RunT>;
    using ParamType = typename Core::ParamType;
    using MetaType = MetaT;
    using DoneFn = typename Core::DoneFn;

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Core(statusBar, parent)
    {
        watchdog_.setSingleShot(true);
        // PMF + receiver=this（自操作槽纪律）：this 亡连接亡。
        // （断开级联的接线已上移 DeviceCore——它只要 finishRun + 无验证 releaseLock，
        //   两样在那一层都够得到。）
        QObject::connect(&watchdog_, &QTimer::timeout, this, &Device::onWatchdogTimeout);
    }

    // （~Device 已消亡：那两行各归其位——**扔锁归 ~DeviceBase**［锁是它的成员，且本口无虚
    //   调用，析构期安全 —— 用户裁］、**收 run 归 ~DeviceCore**［finishRun 是那层的口］。）

    // ── 主动知识公开口（虚 = 族基通路，实现在官邸；纯函数纪律：同 meta 同输出）──
    // 消费者 = 本层两钩子；meta 由 onPreStart **原物透传**（shared_ptr——用字段者自解 meta->、
    // 不用者不碰，解引用归用者 [代客解引用铁律]）。（历史沿革已压缩 [二十五裁 /compact]，详档案。）
    // 一次运行的启动命令（二十五裁改名 buildCommands→buildStartCommands——与 buildStopCommand 对称）。
    [[nodiscard]] virtual QList<QByteArray> buildStartCommands(std::shared_ptr<const MetaT> meta) const = 0;
    // 设备级中止命令（默认无——"如何停这台设备"是设备自身属性、不随 run 走，故无 meta 形参）。
    // **空表 = 无停机协议，结构性不上线**：连发口对空表零次循环，一个字节都不到 Handle——
    // "空"不需要谁判，循环形状即门（二十五裁核账，详 DeviceCore::send 注）。
    [[nodiscard]] virtual QList<QByteArray> buildStopCommand() const { return {}; }
    // 重发节拍 ms（看门狗表长）。
    [[nodiscard]] virtual int expectedDurationMs(std::shared_ptr<const MetaT> meta) const = 0;

private:
    // [主] **外围就位**：发启动命令 + 起表。返回"备好了没"——**发不出去基本就是设备没连接**，
    //   返 false 即下半不上架（"从代码检查变成执行依赖"[用户]）。
    //   次序：先发命令再起表——表是给这条命令计时的。
    [[nodiscard]] bool onPreStart(std::shared_ptr<const MetaT> meta) override
    {
        // 不解引用：meta 原物透传给 build 二口，各自解自己要用的字段（全栈裁补——本口只转运、不代解）
        if (!this->send(buildStartCommands(meta)))
            return false;
        watchdog_.start(expectedDurationMs(meta));
        return true;
    }

    // [主] **外围撤除**：停表 + 发停机命令（run 已收，此刻发才不会打扰新 run）。
    //   ~DeviceCore 兜底路径上本口退化空体（官邸已半毁）——那时发不出停机命令，已记账。
    void onPostStop(std::shared_ptr<const MetaT> /*meta*/) override
    {
        watchdog_.stop();
        this->send(buildStopCommand());
    }

    // [主] 看门狗到点 = **失败重发**（用户裁："onWatchdogTimeout 当然是失败重发了"——不是
    //   超时失败。重试权由此从协程体回到设备层：同一个 meta 继续跑）。
    //   **重发 = 换整个 RunState**（2026-07-18 十六裁：collector 去原子化成 [仅 worker] 普通成员，
    //   主线程不再 store(nullptr) 清斗）：拷出 meta/onDone 造新 RunState（新斗天生空 = "从零收"）、
    //   **CAS 顶替**进 run_。CAS 而非 store：load 与写回之间判齐/取消可能已摘槽，store 会把收过
    //   尾的 run 尸体塞回去（复活僵尸——表重新起了、deliver 却已发出），CAS 失败即本次到点作废
    //   让位。在飞旧 rs 不打搅（worker 往旧斗攒完也无妨）：判齐支 CAS(旧 rs) 必失败——成果丢弃、
    //   下一包进新斗从零收。与旧写法（清斗当场弃收）同为"撞看门狗多收一轮"，本写法多攒一组废
    //   数据——小概率事件，换热路径每包少一次原子加载 [用户权衡]。
    //   **onDone 拷的是份额不是闭包**（十七裁 Resumer 独苗：本处正是"std::function 拷贝即拷贝
    //   闭包、one-shot 态分裂"的案发现场——曾靠"摘槽仲裁保至多一份被调"的推理兜底 [旧 rs 顶替
    //   离槽永无再入]，用户裁"罪在回调"遂类型根治：闭包禁拷贝 + shared_ptr 递交，新旧载体共享
    //   同一只恢复器，exchange 那道门跨载体唯一）。摘槽仲裁仍是第一道门，但不再是唯一防线。
    //   **裸读而非包一层 currentMeta()**（用户裁："读取 Meta 是敏感操作，裸读取，如果有风险
    //   能直接看出来"）——`run_.load()` 写在字面上，这次跨线程原子读就藏不住。
    //   （挂账 [十六裁发现]：原注"发失败也照样起表→下一拍自愈"与实现不符——onPreStart 发失败
    //   短路在起表**之前**，瞬时发失败即重试链断 [真断连由 connectionChanged 级联收 run 兜底]，
    //   要不要改成"失败也起表"待裁。）
    void onWatchdogTimeout()
    {
        auto rs = this->run_.load();
        if (!rs)
            return;
        auto fresh = std::make_shared<typename Core::RunState>(rs->meta, rs->onDone); // 新斗天生空
        if (!this->run_.compare_exchange_strong(rs, std::move(fresh)))
            return; // 判齐/取消/顶替已抢先——run 已不是那个 run，本次到点作废
        onPreStart(rs->meta); // 同一 meta 原件重发 + 重新起表（新载体已上架；不 *rs->meta——零代解）
    }

    // [仅主] 重发看门狗：单发；onPreStart 起表（表长 = expectedDurationMs）、onPostStop 停表
    // ——**表的起停全在那两口里**，故 finishRun 不必是虚函数（见下半 finishRun 注）。
    QTimer watchdog_;
};

// 具体设备（SerialDevice / PcapDevice）连同各自的 Session / Handle
// 定义在各自的 <XxxDevice.h> 里——Session 形态不对齐，经 Device 二次封装才对齐。

// ============================================================
// Locker — per-run 锁的所有者 + 一组设备的 RAII 加锁/释放（层级在 Device/DeviceLock 之上）
//
// 协程顶部 `Locker locker(co_await SelfLock{}, ptz_, daq_);`：收 **promise 出生自造的 per-run
// 锁**（回调焊死——二十六裁创建权移交，本类不再造锁），逐台 tryLock（&& 折叠，任一失败
// 短路）；operator bool 报是否全部加锁成功，协程一行 `if (!locker) co_return` 即可。锁的
// 强引用 = promise（生）+ 本对象（用）双持，设备以 weak 观测。
// （锁为何要 `co_await` 取：lock_ 是 promise 的成员，而**协程体够不到自己的 promise**
//  ——SelfLock 是个不挂起的小等待器，只为把它取出来，见 DeviceCoro.h。）
//
// 析构逐台 releaseLock(lock)——设备端弱引用当场摘清（未获 / 他占的设备谓词不匹配，不会误伤
// 别的模块，部分加锁失败时也能安全收尾）；锁对象随协程帧亡（promise 持股到帧毁——设备侧
// 已零引用，晚亡无害）。任何出口（早退 / 失败 / 取消 / 协程帧销毁）都自动释放。
//
// 取锁句柄：协程把 locker.lock() 传给 RunAwaiter——它既是 start 的鉴权凭据，也是收 run 的
// 凭据（等待器的取消闭包即 {dev.finishRun(lock)}，与 start(…, lock) 对称：**持锁者开 run、
// 持锁者收**）。锁不外泄给 RUNManager——手动 stop 走协程槽 reset（~DeviceCoro 打 cancel_）；设备扔锁走锁自带
// 的回调（见 DeviceLock 注）。
// ============================================================
template <typename... Devs>
class Locker
{
public:
    // lock = 本协程自带的 per-run 锁（promise 出生自造、回调焊死——经 SelfLock 取来 [二十六
    // 裁：本类不再造锁，创建权移交 promise]；裸调用方自造 make_shared<DeviceLock>({}) 传入）。
    explicit Locker(DeviceLockPtr lock, Devs &...devs)
        : lock_(std::move(lock)), devs_(devs...)
    {
        ok_ = std::apply([this](Devs &...d)
                         { return (d.tryLock(lock_) && ...); }, devs_);
    }

    ~Locker()
    {
        std::apply([this](Devs &...d)
                   { (d.releaseLock(lock_), ...); }, devs_);
    }

    // 全部设备加锁成功才为 true；任一失败即 false（已加的那几台由析构释放）。
    explicit operator bool() const noexcept { return ok_; }

    // 传给 RunAwaiter 的锁句柄（Device::start 鉴权）。
    [[nodiscard]] const DeviceLockPtr &lock() const noexcept { return lock_; }

    Locker(const Locker &) = delete;
    Locker &operator=(const Locker &) = delete;

private:
    DeviceLockPtr lock_; // per-run 锁份额（promise 同持强引用；设备 weak 观测）
    std::tuple<Devs &...> devs_;
    bool ok_ = false;
};
