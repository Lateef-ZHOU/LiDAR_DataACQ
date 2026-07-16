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
#include "Device/HandleBase.h" // Handle<> / RXRuling / TXRuling / DataCallback / FramePtr

// ============================================================
// DeviceLock — 模块级排他令牌（纯 identity 令牌，非 QObject）
//
// 没有任何按设备区分的状态——单一类型即可。每次 run 由协程内的 Locker 现场 new 一把
// （非持久复用），名下多台设备的弱引用都指向同一把（单轴 = GMB + DAQ + sleep 共享）。
// 锁的唯一强引用在 Locker：协程出口 ~Locker 释放，锁随之死，所有 weak 过期。
// 禁拷贝，object identity 即权限。
//
// **取消桥已随断联连坐一并处决**（2026-07-14 三层分离：Session 断线重连内政化、对上
// 透明——"设备断联 → 经锁唤醒挂起协程"的唯一真实触发源消失，registerSuspend /
// requestCancel / onCancel_ 死代码化删除）。协程取消只剩两源：手动 stop（RUNManager 持
// DeviceCoro，直接 DeviceCoro::cancel → promise.cancel）+ 看门狗超时（Device 层看门狗
// [四十续内迁]）——数据断流（断线/手动 close()）统一由超时兜底收场。
// ============================================================
class DeviceLock
{
public:
    DeviceLock() = default;
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
};

using DeviceLockPtr = std::shared_ptr<DeviceLock>;

// ============================================================
// DeviceBase — 设备非模板基类：锁层骨架（NVI）+ identity 鉴权
//
// 把"不碰模板"的锁 / 取消职责收成一条直线基类——取代旧的 ICancellable 旁支 +
// 独立的 DeviceManager 层。加锁 / 放锁 / 取消的逻辑（lockMatches 判定 + lock_
// 增删）是模板无关的，落在这；唯独触及设备模板的两件事——"下级是否就绪"与"停当前
// 任务"——以虚钩子（私有 deviceIsOpen / 公开纯虚 stop）下放给模板层 Device<H,M>
// 实现（覆写可留私有——访问控制只管调用不管覆写）。tryLock / releaseLock 有真骨架故
// 保持公开非虚；stop（原名 cancel，随三层四口形制统一改名）直接公开纯虚。
//
// ── NVI 纪律（全栈基类统一）──：protected 域只放 const 数据（statusBar_）；锁谓词与 lock_
// 全私有，以 friend 白名单仅授权框架中层 Device<H,M>（friend 不随继承传递——具体设备摸不到）。
//
// 协程 promise 持一个 DeviceBase*（"当前正在跑的设备"），手动 stopAcq 时 dev->stop()
// （公开纯虚直分派到模板层私有 override 的 finishRun()）。断联触发源已随三层分离
// 处决（Session 重连内政化、对上透明——数据断流由看门狗超时兜底）。
//
// QObject：本基类即承载 QObject，使 QObject ← DeviceBase ← Device<H,M> 成一条直线
// （Device 的 invokeMethod / connect 都靠它）。本层无自有 signals/slots，不需 Q_OBJECT。
//
// 鉴权——对外只有两种口径，共用锁谓词 lockMatches(p)=空闲 OR 锁匹配：
//   ① 严格（tryLock / Device::start）= lockMatches + 下级就绪(deviceIsOpen→handle.isOpen)
//   ② 宽松（release / stop）          = lockMatches（不查就绪，收尾清理也要能跑）
//   · 空闲时任何锁（含 null）都过 lockMatches —— release/stop 是 no-op，无害。
//   · 设备被 A 占用时 B（或 null）过不了 —— 跨模块 kill 天然失效。
// ============================================================
template <typename HandleT, typename MetaT> class Device; // 前向声明：friend 白名单用

class DeviceBase : public QObject
{
public:
    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar) {}

    // 加锁（严格口径：lockMatches + 设备已连）。实现见类外。
    [[nodiscard]] bool tryLock(const DeviceLockPtr &lock);

    // 归还锁（三段式，与 finishRun 对称）。实现见类外。
    void releaseLock(const DeviceLockPtr &lock) noexcept;

    // 停当前 run / 取消挂起协程（公开纯虚，无皮；四口词汇——Device 的 stop 对位 Session/
    // Handle 的 stop。Device<H,M> 私有 override 成 finishRun()（收 run 兼递交空成果），调用方持 DeviceBase*，
    // 访问控制只看静态类型，私有 override 不挡道）。
    virtual void stop() noexcept = 0;

    // （成果的处理/保存链路已前移官邸 onRX：判齐当场就地 consume——协程零投帧动作。）

protected:
    // 唯一 protected 成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

private:
    // 框架中层白名单：锁谓词 / lock_ 仅 Device<H,M> 可触（friend 不随继承传递——具体设备摸不到）。
    template <typename H, typename M> friend class Device;

    // ── 私有虚可变点：由模板层 Device<H,M> 实现 ──
    [[nodiscard]] virtual bool deviceIsOpen() const noexcept = 0; // → handle().isOpen()（层级不变量：上级 start 判下级就绪）

    // 锁谓词：自身未加锁（空闲）或锁匹配。release / stop 直接用。
    [[nodiscard]] bool lockMatches(const DeviceLockPtr &p) const noexcept
    {
        return lock_.expired() || lock_.lock() == p;
    }
    // 严格谓词：锁验证 + 下级就绪。tryLock 与中层 Device::start 用。
    [[nodiscard]] bool canEngage(const DeviceLockPtr &p) const noexcept
    {
        return lockMatches(p) && deviceIsOpen();
    }

    std::weak_ptr<DeviceLock> lock_; // 本设备的弱锁（identity 鉴权；绝不对外泄露）
};

// ============================================================
// DeviceBase — inline 实现
// ============================================================

// 加锁 ── 严格口径：canEngage（lockMatches + deviceIsOpen）通过则持有锁。
// 失败（设备被他人占用 / 未连接）即返 false，不改变状态。
inline bool DeviceBase::tryLock(const DeviceLockPtr &lock)
{
    if (!canEngage(lock))
        return false;
    lock_ = lock;
    return true;
}

// 归还锁 ── ① 宽松口径 lockMatches 校验（不查就绪——收尾清理也要能跑）；② clearLock
// 清本设备锁态。唯一调用方 = ~Locker（协程出口，此刻协程已被唤醒/取消）。
// （原第三段"经锁 requestCancel 通知"随取消桥处决删除——断联触发源消失后它对 ~Locker
//   路径恒为 no-op 仪式，纯死代码。）
inline void DeviceBase::releaseLock(const DeviceLockPtr &lock) noexcept
{
    if (!lockMatches(lock))
        return;
    lock_.reset(); // clearLock：清本设备锁态
}

// ============================================================
// DeviceCore<HandleT, MetaT> — 设备模板层·下半：run 状态机件 + I/O 通路（垂直分工小分层）
//
// 四十续（2026-07-15）看门狗内迁拆分：原 Device 一分为二——本类持 run 状态机碎片
// （startRun / finishRun 收 protected 域，供上半组装）与 I/O 通路（handle_ /
// dispatch_ / 官邸虚 onRX·onTX），上半 Device<H,M> 补编排（鉴权 start + 主动知识
// build 三口 + 看门狗 QTimer）。**这俩类更像一个类**——继承只表达简单的垂直分工（小分
// 层），与 NVI 的大分层（跨模块契约）不同 [用户裁]；protected 碎片即"层内私有"，NVI
// "protected 只放 const 数据"纪律于小分层内不适用（碎片函数正是给上半的装配件）。
// finishRun 是唯一虚碎片：收 run 必须捎带停表而表住上半——本层判齐 hop 动态分派上去。
//
// ── 一次运行 = RunState{weak meta, one-shot 恢复器} 的原子槽 run_（载荷即状态位）──
//   **RunState 复辟**（2026-07-16）：2026-07-07 曾以"'meta + 回调'再包一层就是变相的 Task"
//   为由处决它，拆成 cachedMeta_ [原子] + onDone_ [仅主] 两份账。**两份账是错的**——"下架"
//   与"摘出 meta/恢复器"遂成两步：判齐支先 store({}) 下架、finishRun 再 promote 必摘空，
//   **consumeData 收 null meta，官邸首句判空即把每一帧都丢了**（真 bug，用户抓出）。今复
//   合为一，理由与当年不同：**不是要建模一个 Task，是要让状态的取放成为一次原子操作**
//   （用户令："想办法把 cachedMeta_ 和 onData 封装在一起"）。
//   · meta 以 **shared_ptr<const MetaT>** 接收、以 weak 存入 RunState：Awaiter 持唯一 shared
//     （存活信号）——亡则 weak 过期，promote 失败即静默丢弃，机制上不碰已亡协程。（本层零
//     主动知识：**命令下发已整个撤出**——基类不硬编码 onStart/onStop [用户]，改由官邸自连
//     runChanged 自行发；见其注 + TODO。）**收集/判齐是官邸虚函数 onRX 的职责**（删减令：
//     收集器家族整体处决——判齐逻辑与收集缓冲直接做官邸虚函数与成员，交付载荷 = FramePtr
//     [官邸判齐产物上抬 shared<const>]）。
//   · 恢复器是 RunState 的另一元（随状态整体上架/摘出）——RunAwaiter 就地成形的类型擦除
//     lambda（捕获等待器与续体），自带 **one-shot 半程特效**：闭包内执行一次 h.resume 即
//     exchange 丢弃 h，幂等是闭包自身性质，不依赖调用方纪律（设备侧"清除原子槽"是第二道，
//     双保险）。恢复逻辑走不出机制层。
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
//        收集器对象亡后，状态载体回到 run 自身）。worker 每包 load 出状态、promote 其 meta
//        递官邸 onRX（判齐参照就是 meta——target/时长皆在其身），Awaiter 持股保活到 resume
//        完成，喂入期主线程换/清架不构成 UAF。代价 = 每包一次 load + refcount ±1（MSVC
//        atomic<shared_ptr> 自旋锁），纳秒级——测不出。
//        **读与清除都是裸原子操作，worker 自己就能做**（判齐支：上来读、判齐即清）；但
//        **递交只在主线程**（finishRun [主]）。官邸收集缓冲 [仅 worker]，跨 run 残留由 run 身份戳自清
//        （见官邸 onRX——原"新鲜容器上架"的等价物）。
//
// ── 数据流（两态：run_ 空 = idle / 非空 = 收集中；本层 dispatch_ 即 handle_ 的 onData
//    [ctor 注入]——与 Handle::dispatch_ 同构，收到字节过官邸 onRX 政策）────────────────
//   主线程（上半 start 鉴权 + 上表）→ startRun：RunState 原子上架 + 发 runChanged(true)
//   worker 拿到包 → dispatch_ **读** run_（空 = idle 丢）+ promote 其 meta（过期 = 协程已亡，
//   丢）→ 官邸虚 onRX(raw, meta) 裁决：Decode = **官邸就地 consume 完**（帧与 meta 都在它手里，
//   直投自家处理器）→ dispatch_ 把成果投回主线程 finishRun 收 run（虚——上半停表后落回本层
//   碎片；本支不清槽）；Drop = 继续收；Reject = 回发 send；exit = 投 finishRun()（预留）
//   finishRun (主) → **exchange 读+清（one-shot 唯一来源）** → runChanged(false) → onDone
//   （成果只交协程——consume 官邸已自办）
//   取消 / 看门狗超时 / 断联级联 / ~Device 兜底（上半）→ 同一个 finishRun()（默认空成果）
//
// ── 上抛通道 ─────────────────────────────
//   运行成果 → 走 one-shot 恢复器：Awaiter 提交时随 RunState 整体上架，由 finishRun 一次
//   exchange 摘出后递交——恢复器向等待器提交数据并恢复协程（用一次即丢弃续体）。
//   （瞬时断联仍对上透明：Session 断线重连内政化、不发 connectionChanged——数据断流卡
//   在重连的在飞 run 由看门狗超时兜底取消。**主动断开**则由上半 Device 监听 handle 的
//   connectionChanged(false) 级联收 run + 清锁 [用户裁，见 Device::onConnectionChanged]。）
//
// ── 基类虚钩子 ──：实现 DeviceBase 的私有虚 deviceIsOpen（→ handle_.isOpen，层级不变
//   量：上级 start 判下级就绪）。公开纯虚 stop **不在本层落地**——收 run 要停表而表在
//   上半（本层遂为抽象件，上下半合体才是完整设备）。releaseLock 纯还锁，不碰任务层。
// ============================================================
template <typename HandleT, typename MetaT>
class DeviceCore : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using MetaType = MetaT; // 给 RunAwaiter / 上半反查运行参数类型（一次运行的唯一事实源）
    // 恢复器形状（RunAwaiter 就地成形 one-shot lambda 装入）：帧进、协程醒。
    // 载荷 FramePtr（shared<const>）：官邸 onRX 判齐成品上抬，**只交协程**（官邸自家的
    // 处理/保存管线已在 onRX 就地投，不经本通道）。空 = 取消/断联/超时。
    using DoneFn = std::function<void(FramePtr)>;

    explicit DeviceCore(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, dispatch_)
    {
    }

    // 析构纪律：停 Handle 的 I/O worker 并 join（幂等：停机票 + breakLoop + wait——四十三
    // 续合并后 Handle 自己就是连接主体，stop 即唯一停机通道）。必须在本层成员析构之前
    // join：否则仍在跑的 worker 线程可能回调 dispatch_/sink 闭包，对半毁对象取成员（UAF）。
    // **run 态兜底收口已前移上半 ~Device**（finishRun + 清锁——那时本层还完整、连接仍在
    // 架，停机命令真发得出去 [原"先 join 后兜底"次序下停机命令必然发进已断连接]）；本层
    // 析构只管自家成员期安全（handle_ 成员析构时的 ~具体Handle 二次 stop 幂等）。
    ~DeviceCore() override { handle_.stop(); }

    // Handle 出借只剩 const 面（官邸发指令 handle().send 皆 const；UI 装饰接线连 handle()
    // 的转发信号——connect 的 sender 本就收 const*）。**非 const 版已删**（四十续用户令：
    // 收紧语义倒逼走正规路子）：外部触达 Handle 的突变面只剩连接/断开——经下方 open/close
    // 代理。
    [[nodiscard]] const HandleT &handle() const { return handle_; }

    // Handle 连断代理（"目前的架构已经很科学了，容许出现 Device 给 Handle 的代理"[用户]）：
    // UI 连接按钮 → open(联合参数)、断开按钮 → close()——与谓词 deviceIsOpen（→
    // handle.isOpen）同族词汇，避开本层四口 start/stop（运行语义）。返回值 = Handle::
    // start 门卫的诚实反馈（连接结果本身经 Handle 转发信号异步回报 UI）。
    bool open(const ParamType &params) { return handle_.start(params); }
    void close() { handle_.stop(); }

    // [主] 单帧 TX（对仗 Handle::send——基类主持裁决动作、官邸裁决 onTX）：Encode = 应用层
    // 信封成品 → handle().send 下行（Handle 自身 onTX 再做传输封装）；Drop = 拒发返 ok 位。
    // ok 位先决——false 一票否决。**onTX 目前对称预留**：三官邸未 override（默认直通）。
    // 官邸自己的 send*/sendParams 仍直连 handle().send（"基类向子类索要封装"不含官邸自发
    // 自成的报文 [用户]）。现激活点 = dispatch_ 的 Reject 支；启动/停机命令改由官邸自连
    // runChanged 时经本口发（TODO——原 startRun/finishRun 的硬编码下发已撤）。
    bool send(const QByteArray &command) const
    {
        const TXRuling r = onTX(command);
        switch (r.act)
        {
        case TXRuling::Drop:
            return r.ok;
        case TXRuling::Encode:
            return r.ok && handle_.send(r.payload);
        }
        return false;
    }

    // [主] 命令组连发（连发语义只在顶层立口 [三十九续："底层提供连发，上级就要逐一支
    // 持"]）：逐帧过 onTX 裁决 + handle 下行、短路失败。**暂无消费者**——原 startRun/
    // finishRun 的命令下发已撤（基类不硬编码 onStart/onStop [用户]）；留作官邸 runChanged
    // 槽发命令组的出口（TODO）。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!send(cmd))
                return false;
        return true;
    }

protected:
    // [主 发射语境] 运行态**虚信号**（对仗 Handle 的 connectionChanged——"这个信号跟 handle
    //   对称，是用来指示运行开始和结束的，可以换个名字贴合语义"[用户]；Device 的"连接"
    //   就是一次 run 的存续，故取 run 词汇）：本层声明发射点，官邸 `signals: void
    //   runChanged(bool) override;` 交 moc 兑现发射体（三十五续虚派发范式，同 Handle）。
    //   发射点：startRun 上架后 true（槽内看 run 必在飞）/ finishRun 收 run 时 false
    //   （**先于 resume**——官邸的停机命令趁协程尚未重启新 run 时发得出去）。
    //
    // **非纯虚、默认空体**（唯一处不同于 Handle 的 connectionChanged 纯虚）：~Device 兜底
    //   要调 finishRun()，那时官邸已半毁——**纯虚在此 = purecall 崩溃**，故留默认
    //   空体让虚调用退化（与原 buildStopCommand"在此会退化到默认空"同一判例）。代价 =
    //   官邸漏声明即静默无信号（"静默默认是信号的脚枪"，但硬崩更不可接受）。
    //
    // **消费 = TODO**：基类**不再硬编码**启动/停机命令的发送（"我们不打算在 DeviceBase 层
    //   提供 onStart 和 onStop 的直接实现，这是一种硬编码"[用户]）——startRun 的 commands /
    //   stopCommands 形参与其 send 已删。改由官邸自连本信号、在自家槽里发命令（对仗 Handle
    //   侧"联动属地化"：需要者自连自家信号），或改由协程完成。**在钩子接好之前，启动/停机
    //   命令实际无人发送**（含原"~Device 兜底停机命令数据化保真"的红利一并失效——官邸半毁
    //   期信号退化空体，那条路不复存在）。
    virtual void runChanged(bool /*running*/) {}

    // ══ run 状态机碎片（四十续："startRun / clearRun / finishRun 拆分放进 protected
    // 域，继承类通过这些碎片重新实现"——供上半 Device 组装，protected 即层内私有）══

    // 一次 run 的状态**一体**（用户令："想办法把 cachedMeta_ 和 onData 封装在一起"）：
    //   原子槽的载荷。**为何合体（真 bug 的根治）**：原先 cachedMeta_ [原子] 与 onDone_
    //   [仅主] 是两份账，"下架"与"摘出 meta/恢复器"遂成两步——判齐支先 store({}) 再 hop，
    //   finishRun 里的 promote 必然摘空 → **consumeData 的 meta 恒为 null，官邸首句判空即
    //   把每一帧都静默丢掉，整条处理/落盘管线根本不响**（2026-07-16 用户抓出）。合体后
    //   摘出 = 一次 exchange，meta 随状态过江，这个洞结构性消失。
    //   meta 仍取 weak：Awaiter 持唯一强引用（存活信号）——过期 = 协程已亡，机制上不碰。
    struct RunState
    {
        std::weak_ptr<const MetaT> meta; // 判齐参照 + 交付出处（强引用在 Awaiter）
        DoneFn onDone;                   // one-shot 恢复器
    };
    using RunStatePtr = std::shared_ptr<RunState>;

    // 碎片① 启动一次 run [主]。同一时刻只有一个 run 在飞（单调度）——正在飞时调，旧 run
    // 被静默顶替（官邸缓冲的旧残留由 run 身份戳自清——见官邸 onRX）。双重就绪检查（上半
    // start 入口 canEngage 已过一道，这里设备层兜底）：避免鉴权通过、协议层恰被停掉的
    // 窗口。一次性动作：run 状态整体原子上架即换态 + 发 runChanged(true)。
    // **启动命令不在此发**（commands / stopCommands 形参与其 send 已删——基类不硬编码
    // onStart/onStop [用户]；官邸自连 runChanged 自行发，见其注 + TODO）。
    [[nodiscard]] bool startRun(std::shared_ptr<const MetaT> meta, DoneFn onDone)
    {
        if (!handle_.isOpen())
        {
            statusBar_.showMessage("协议层未启动，无法启动运行计划");
            return false;
        }
        if (!meta)
        {
            statusBar_.showMessage("运行参数为空，无法启动");
            return false;
        }
        run_.store(std::make_shared<RunState>(RunState{std::move(meta), std::move(onDone)}));
        runChanged(true); // 虚派发即发射：上架先于发射——槽内看 run 必在飞
        return true;
    }

    // 碎片② **收本轮 run**（唯一虚碎片，[主]——收 run 必须捎带停表而表住上半，运行期动态
    //   分派到上半 override [停表 + 调回本层实体]；**原 stopRun 已并入本口** [用户裁]）：
    //   判齐递交、取消、看门狗超时、断联级联、~Device 兜底——**全打这一个口**。
    //
    // **本口自己就是 one-shot 的**（用户裁的要害）：读 + 清由自家一次 `run_.exchange({})` 完成
    //   ——谁抢到谁递交，抢空即 no-op。这正是"finishRun 不适合接受 RunStatePtr"的由来：
    //   **rs 若由调用方读好递进来，它就是第二份账**（dispatch_ 早读的那个 rs 与槽的真实状态
    //   可能已经不一致），one-shot 就得再靠一张票据兜——两份账的老病（刚被 RunState 合体
    //   治过一次，不能在这儿复发）。**槽本身即唯一的 one-shot 令牌。**
    //   形参 result 默认 nullptr：判齐支传帧，其余各口直接 `finishRun()`。签名"有点改回原样
    //   的味道，但是架构应该升级了"[用户]——旧的 finishRun(nullptr) 读的是 cachedMeta_ +
    //   onDone_ 两份账（那正是丢帧 bug 的根），今读的是一体槽。
    //   releaseLock 不进这条路——锁层与停机解耦（锁态兜底在 ~Device 与本口并肩收口）。
    //
    //   · 摘到空 = 没 run 可收（空闲兜底 / 二次收尾 / 已被别人抢先递交）：全程 no-op。
    //     "有 run 在飞"的真值就是摘出物非空。
    //   · **runChanged(false) 先于 onDone**：官邸停机命令要赶在协程可能立刻 co_await 新 run
    //     之前发出（**停机命令本身不在此发**——基类不硬编码 onStop [用户]，见 runChanged
    //     注；代价：原"数据化 → ~Device 半毁期照发保真"红利失效，钩子接好前无人发——TODO）。
    //   · **成果只交协程**：数据链路钩子 consumeData 已删——判齐当场官邸 onRX 自己就 consume
    //     了（它手里既有帧也有 meta）。连带红利：本口**连 meta 都不再需要**（原"先 promote
    //     再 onDone"的讲究随之消失），且投递管线少一次线程跳（worker 直发，不经主线程转手）。
    //   · 恢复器 one-shot：谁重复调都幂等（第二道保险，第一道是本口的 exchange）。
    virtual void finishRun(FramePtr result = nullptr)
    {
        const RunStatePtr rs = run_.exchange({}); // 读 + 清（原子）——one-shot 的唯一来源
        if (!rs)
            return;
        runChanged(false); // 先于 resume——官邸停机命令趁协程未重启新 run 时发
        if (rs->onDone)
            rs->onDone(result);
    }

private:
    // 层级不变量：Device 运行的前提是 Handle 已激活（上级 start 判下级就绪；DeviceBase
    // 私有虚——覆写私有虚合法，锁骨架经此够到模板层）。
    [[nodiscard]] bool deviceIsOpen() const noexcept override { return handle_.isOpen(); }

    // ══ 协议决策层（RX/TX 两口，私有虚——官邸的政策实现面：懂协议、判齐/封装；对仗
    //    Handle 的 onRX/onTX，Device 与 Handle 各在本层有对称的 RX/TX 裁决器 [用户裁]。
    //    同名不冲突——分属两条继承链 [DeviceCore 派生 vs Handle 派生]）══
    // [worker] RX 裁决口（原 onSink→onRX，返回 RXRuling 对齐 Handle）：**语义解析 + 收集 +
    //   判齐一站**（原 parseData 虚 + Collector 家族职责合并——收集缓冲/滑窗做官邸成员
    //   [仅 worker]，判齐参照 = 形参 meta [target/时长皆在其身]）。裁决动作（dispatch 派发）：
    //   · Decode = 判齐成品（payload 上抬 FramePtr hop 交付）；
    //   · Drop = 未完成继续收 / 纯副作用（原"返回空"的等价物）；
    //   · Reject = 回发响应（payload = 应答帧，dispatch 投主线程 handle().send）；
    //   · exit = 收 run（预留，现无官邸产出）。
    //   跨 run 残留自清：官邸以 meta 对象地址做 run 身份戳（同 run 同对象、新 run 新
    //   make_shared），首包见新戳即清缓冲——原"新鲜容器上架"的等价物。
    //   **meta 递 shared_ptr 原物，不代客解引用**（铁律 [用户]——判空/解引用全归使用端；
    //   dispatch_ 的 promote 判空是它自家的 idle/协程已亡门，不是替官邸做的判断）。
    [[nodiscard]] virtual RXRuling onRX(const QByteArray &raw,
                                        const std::shared_ptr<const MetaT> &meta) = 0;

    // [主] TX 裁决口（对称 onRX；上方 send 主持动作、官邸裁决）：应用层封装的政策落点。
    //   **默认对称预留直通**（非纯虚——RX 判齐是每台设备必须，TX 应用层封装现由官邸
    //   build*/send* helper 担、onTX 与它们重叠即"不明朗"[用户]，故给默认不强制 override；
    //   需要 TX policy 的官邸再覆写）：Encode 原 payload 直通 handle().send（Handle 自身
    //   onTX 再做传输封装——两层信封各司其层）。取材直读 params_/属地活值（send 全 [主]）。
    [[nodiscard]] virtual TXRuling onTX(const QByteArray &payload) const
    {
        return {TXRuling::Encode, true, payload};
    }

    // （原 [主] 数据链路钩子 consumeData 已删——"consume 其实没那么必要，其实可以由 onRX
    //   来完成，子类判断数据已经收集完成，自己就已经可以着手 consume 了"[用户]：判齐当场
    //   官邸手里既有帧也有 meta，无须再让机制层跳回主线程转交一次。前提"每次都要传 meta 到
    //   onRX"本就不是代价——dispatch_ 每包必读 meta 判有无 run，顺手就传。）

    // [worker] 裁决派发**闭包本体**（对仗 Handle::dispatch_——每层的字节入口都是成员闭包，
    //   注入下层当其 onData：本闭包即 handle_ 的 onData [ctor 注入]，Handle 的 Decode 产物
    //   直落于此）。与 Handle::dispatch_ 如出一辙，动作按 Device 所在层适配：**上来就读**
    //   run_（空 = idle 丢包）+ promote 其 meta（局部强引用保活整包处理期，Awaiter 持股续命
    //   到 resume 完成）→ 官邸虚 onRX 裁决 → RXRuling 派发：
    //   · Decode：判齐成品——**官邸 onRX 里已就地 consume 完**（它手里既有帧也有 meta），
    //     本支只管把成果投回主线程 finishRun 收 run（虚分派：上半停表后落回本层碎片）。
    //     **本支不清槽**：读+清+递交是 finishRun 一次 exchange 的整体动作，早读的 rs 不能拿
    //     去递交（见 finishRun 注）。原先"先 store({}) 下架、finishRun 再 promote meta 必摘空、
    //     consumeData 恒收 null 而丢帧"的洞——随 consumeData 删除、meta 交付点前移 onRX 而消失；
    //   · Reject：回发响应——worker→主投递，直调自家 send（过本层 onTX 裁决下行；载荷自持
    //     = 官邸 onRX 组好的应答帧，值捕保活）；
    //   · Drop：继续收 / 纯副作用支（半帧未齐 / 不认识的种类）；
    //   · exit：本帧裁定收 run——投递主线程 finishRun()（对仗 Handle exit→stop，Device 的"停"
    //     = 收 run；worker 不自碰递交 [仅主]。现无官邸产出，预留形制）。
    //   取消/超时与本包判齐赛跑：**递交口自己就是 one-shot**（谁的 exchange 抢到谁递交，另一
    //   方摘空即首句返回）——不必在此清槽抢跑。**声明必须先于 handle_**（成员按声明序初始化，
    //   ctor 把本闭包转交 Handle 当 onData）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        const RunStatePtr rs = run_.load();
        if (!rs)
            return; // idle：无 run 在飞
        const auto meta = rs->meta.lock();
        if (!meta)
            return; // 协程已亡（Awaiter 过期）：静默丢——机制上不碰已亡协程
        RXRuling r = onRX(raw, meta); // 递 shared_ptr 原物——**不代客解引用**（铁律 [用户]）
        switch (r.act)
        {
        case RXRuling::Decode:
            // **不在此清槽**：读+清+递交是 finishRun 一次 exchange 的整体动作——早读的 rs 不
            // 能拿去递交（那就成了第二份账）。代价：判齐到主线程递交之间本 run 仍受喂——喂
            // 进去的字节由下个 run 的身份戳清掉（见官邸 onRX），窗口 = 一个事件循环轮次；窗口
            // 内若又攒齐一帧会多投一次，第二次 finishRun 被 exchange 摘空挡掉（Hfnl 帧周期
            // 秒级 >> 窗口毫秒级，实际不可达；Sqaf 无 consume；Sleep 已撤表）。
            QMetaObject::invokeMethod(
                this,
                [this, f = std::make_shared<const QByteArray>(std::move(r.payload))]() mutable
                { finishRun(std::move(f)); }, // 递交（成果交协程；consume 官邸已自办）
                Qt::QueuedConnection);
            break;
        case RXRuling::Reject: // 回发响应：worker→主投递，直调自家 send（过 onTX 裁决下行）
            QMetaObject::invokeMethod(this, [this, payload = std::move(r.payload)]
                                      { send(payload); });
            break;
        case RXRuling::Drop:
            break;
        }
        if (r.exit) // 本帧裁定收 run（对仗 Handle exit→stop；Device 的"停"= finishRun()）
            QMetaObject::invokeMethod(this, [this] { finishRun(); });
    };

    HandleT handle_;

    // [跨线程：原子] run 状态槽兼状态机（空 = idle / 非空 = 收集中——原 cachedMeta_ 原子槽
    // 与 onDone_ 单槽**合一** [用户令]，载荷见 RunState）：**本槽即唯一的 one-shot 令牌**。
    // 只两个动作点：startRun 整体上架 [主]；finishRun 一次 `exchange({})` 读+清+递交 [主]
    // ——谁抢到谁递交、抢空即 no-op（原 clearRun 与 stopRun 两口皆已并入：前者是 dispatch_
    // 用不着的合一口，后者与 finishRun 本就是同一件事 [用户裁]）。dispatch_ [worker] **只
    // load 观测、不清槽**（判齐参照 = 其 meta，promote 出局部强引用保活整包处理期）。
    // 内层 meta 仍 weak：Awaiter 亡则自动过期（机制上不碰已亡协程）。
    // MSVC atomic<shared_ptr> 自旋锁实现（非 lock-free），每包一次 load + refcount ±1，
    // 纳秒级——测不出。
    // （原 stopCommands_ 已随"基类不硬编码 onStart/onStop"[用户] 处决——主动知识不再落地
    //   本层；停机命令改由官邸自连 runChanged(false) 自行发 [TODO，见 runChanged 注]。）
    std::atomic<RunStatePtr> run_;
};

// ============================================================
// Device<HandleT, MetaT> — 设备模板层·上半：编排 + 看门狗 + 主动知识（族根名义所在——
// 别名 SerialDevice/PcapDevice/SleepDevice 与官邸继承面皆指本类）
//
// 四十续看门狗内迁（"给 Device 继承一个类……重新实现 startRun 和 stopRun，通过这些碎片
// 函数；buildStart 和 buildStop 也弄到继承类里"[用户]）：主动知识（启动/停机命令、看门狗
// 时长）的衍生与消费全回设备层——start 三参瘦身（awaiter 只递 meta + 恢复器 + 锁，随之
// 瘦成纯桥接，见 DeviceCoro.h），build 三口本层就地衍生（虚 = 族基通路，官邸实现照旧），
// 看门狗 QTimer 常驻本层成员（PMF 自连；原 awaiter 自持"寿命 ⊆ 挂起期"的自停红利改由
// finishRun 每次收 run 必停表兑现——超时/判齐/取消/析构全汇唯一虚碎片，迟到 fire 结构
// 不可能）。与下半 DeviceCore 更像一个类（垂直分工小分层）：本层无自有状态机，全部动作
// 经 protected 碎片组装——
//   start     = canEngage 鉴权 + build 衍生 + startRun 碎片 + 看门狗上表
//   finishRun = 停表 + 下半碎片（override：判齐 hop / 取消 / 超时 / 析构全汇于此）
//   stop      = finishRun()（DeviceBase 公开纯虚在本层落地——调用方持 DeviceBase*）
// ============================================================
template <typename HandleT, typename MetaT>
class Device : public DeviceCore<HandleT, MetaT>
{
public:
    using Core = DeviceCore<HandleT, MetaT>;
    using ParamType = typename Core::ParamType;
    using MetaType = MetaT;
    using DoneFn = typename Core::DoneFn;

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Core(statusBar, parent)
    {
        watchdog_.setSingleShot(true);
        // PMF + receiver=this（自操作槽纪律）：超时与取消同形收 run；this 亡连接亡。
        QObject::connect(&watchdog_, &QTimer::timeout, this, &Device::onWatchdogTimeout);
        // 正常断开级联（用户裁：正常断开 Device 必清 run + 锁）：监听 handle 的
        // connectionChanged(false)——**只在主动断开/析构时发**（瞬时掉线由 Handle 内部静默
        // 重连、不发 false，对上透明对瞬时掉线仍成立；数据断流卡在重连由看门狗超时兜底，
        // 两者互补）。虚派发信号，具体 HandleT moc 兑现；AutoConnection worker→主自动 queued，
        // 槽落主线程碰状态机/锁安全。PMF + receiver=this：this 亡连接亡。
        QObject::connect(&this->handle(), &HandleT::connectionChanged, this,
                         &Device::onConnectionChanged);
    }

    ~Device() override
    {
        // 兜底收口两件套（"finishRun 了为何不 releaseLock——这俩是同等的"[用户]）：
        // ① finishRun() 收 run——"任务在飞时强销协程"（唯一路径 ~RUNManager：协程
        //    成员先于设备析构，coro-teardown 只 reset 锁不停设备）遗留的运行态在此收口：
        //    停表 + 下架 meta 静默 worker + 闪空恢复器。本析构体内本层还完整（虚分派落自家
        //    override，watchdog_ 在架）。空闲设备调它是 no-op（摘出物皆空）。
        //    **此路径发不出停机命令**：官邸已半毁，finishRun 里的 runChanged(false) 虚调用
        //    退化到默认空体（正因如此该信号不设纯虚——否则 purecall 崩溃，见其注）。原
        //    "停机命令数据化 → 半毁期照发保真"的红利随 stopCommands_ 处决失效——记账在案。
        // ② 清锁态——与收 run 同等的兜底（releaseLock 的自家形态：identity 校验对自己
        //    恒真，径直 reset；正常路径锁仍归 ~Locker 释放，此处只兜设备先亡的残局）。
        finishRun();
        this->lock_.reset();
    }

    // ── 下发运行（四口之 start——"Device 连接" = 一次 run 的存续，高层协议处理即采集
    // 过程；对位 Session.start(params)/Handle.start(params)，各层 start 各带各的参数）──
    // 三参瘦身（四十续：主动知识回迁本层，awaiter 不再衍生/代持）。严格口径：canEngage
    // （lockMatches + 下级就绪 [handle.isOpen]；lock 为空即裸路径）。meta 判空归本层
    // （下方 expectedDurationMs 衍生要解引用——谁解引用谁判空）；衍生次序局部量顺序化
    // （严禁实参位置 std::move(meta) 与 *meta 共存——实参求值序不定）。startRun 碎片过则
    // 上表，看门狗时长 = expectedDurationMs(meta)（超时打 finishRun()，重试权归协程体）。
    // **启动/停机命令的衍生与下发已从本口撤出**（基类不硬编码 onStart/onStop [用户]——
    // buildCommands/buildStopCommand 遂暂无消费者，见其 TODO）。
    [[nodiscard]] bool start(std::shared_ptr<const MetaT> meta, DoneFn onDone, const DeviceLockPtr &lock)
    {
        if (!this->canEngage(lock) || !meta)
            return false;
        const int durationMs = expectedDurationMs(*meta);
        if (!this->startRun(std::move(meta), std::move(onDone)))
            return false;
        watchdog_.start(durationMs);
        return true;
    }

    // ── 主动知识公开口（四十续回迁："buildStart 和 buildStop 弄到继承类里"[用户]；虚 =
    //    族基通路 [实现在官邸]；纯函数纪律不变：同 meta 同输出）──
    //
    // **TODO（命令下发钩子未定）**：下面两个 build 口**目前无消费者**——基类不再硬编码
    //   onStart/onStop（"这是一种硬编码"[用户]），start/finishRun 已不衍生也不发命令。
    //   待定方案：① 官邸自连 runChanged(bool) 在自家槽里发（则这两口该降为官邸私有
    //   helper，本层声明取消）；② 交协程完成（则命令知识随编排走）。在钩子接好之前
    //   **启动/停机命令实际无人发送**——设备发不出 p0/p1、云台停不下来、Sleep 撤不了表。
    // 一次运行的启动命令。
    [[nodiscard]] virtual QList<QByteArray> buildCommands(const MetaT &meta) const = 0;
    // 设备级中止命令（默认无——DAQ 无 abort 协议）。"如何停这台设备"是设备自身属性，
    // 不随 run 走（故无 meta 形参）。
    [[nodiscard]] virtual QList<QByteArray> buildStopCommand() const { return {}; }

    // 完成看门狗时长 ms（**唯一仍在消费的主动知识口**：start 衍生上表）。
    [[nodiscard]] virtual int expectedDurationMs(const MetaT &meta) const = 0;

private:
    // DeviceBase 公开纯虚的落地（调用方持 DeviceBase*，私有 override 不挡道——访问控制
    // 只看静态类型）：外部取消 = 收 run，与超时同形。
    void stop() noexcept override { finishRun(); }

    // 唯一虚碎片的上半实现：停表 + 下半碎片。判齐递交（下半 dispatch_ 投回主线程后虚分派）/
    // stop 取消 / 看门狗超时 / 断联级联 / ~Device 兜底全汇于此——表常驻本层，每次收 run 必
    // 停，迟到 fire 结构不可能（对齐原 awaiter 自持表"寿命 ⊆ 挂起期"的自停红利）。停表无条件
    // （rs 空时下半首句即返，停一张没上的表是 no-op）。
    // 默认实参在覆写处**必须重申**（默认实参不随继承走、且按调用点静态类型解析——本层各口
    // 以 Device* 调 finishRun()，取的就是这一份；两处同为 nullptr，静态/动态不会打架）。
    void finishRun(FramePtr result = nullptr) override
    {
        watchdog_.stop();
        Core::finishRun(std::move(result));
    }

    // [主] 看门狗超时（PMF 自连槽）：与取消同形收 run（发停机命令 + 恢复器闪空——协程侧
    // 超时与取消不分辨，文案合并"超时 / 失败 / 取消"；重试权归协程体——超时重试 = 协程
    // 重新 co_await 全新 run）。幂等：判齐/取消已收场的迟到语义不存在（finishRun 必停表），
    // 防御上打进空状态机也是 no-op（摘出物皆空 + one-shot 恢复器双保险）。
    void onWatchdogTimeout() { finishRun(); }

    // [主] 正常断开级联槽（用户裁：正常断开 Device 必清 run + 锁——锁与采集本是语义独立
    // 的两个状态，唯一的依赖就在这条断开路径上）：① 清 run = finishRun()（停表 + 收
    // run + 发停机命令[连接已断，连发口判空 no-op]）；② 清锁 = lock_.reset()（weak 复位，设备
    // 立即对他模块可用；强锁仍在协程 Locker，其出口 releaseLock 幂等 no-op）。两步皆幂等
    // ——"有 run 就清、有锁就清、没有即 no-op"内建在幂等里，不必显式判有无。connected==true
    // 不动作（Device 不自启 run）。仅主动断开/析构触发（见 ctor connect 注）。
    void onConnectionChanged(bool connected)
    {
        if (connected)
            return;
        finishRun();
        this->lock_.reset();
    }

    // [仅主] 完成看门狗（四十续内迁：原 awaiter 自持——现常驻本层成员）：单发；start 上
    // 表（时长 = expectedDurationMs(meta)）、finishRun 停表。
    QTimer watchdog_;
};

// 具体设备（SerialDevice / PcapDevice / SleepDevice）连同各自的 Session / Handle
// 定义在各自的 <XxxDevice.h> 里——Session 形态不对齐，经 Device 二次封装才对齐。

// ============================================================
// Locker — per-run 锁的所有者 + 一组设备的 RAII 加锁/释放（层级在 Device/DeviceLock 之上）
//
// 协程顶部 `Locker locker(ptz_, daq_, sleep_);`：构造即现场 new 一把 DeviceLock（本 run
// 独有，不复用持久锁），再逐台 tryLock（&& 折叠，任一失败短路）；operator bool 报是否
// 全部加锁成功，协程一行 `if (!locker) co_return` 即可。锁的唯一强引用在本对象，设备
// 以 weak 观测、promise 以 weak 观测——与 Device 之于 Task 对称。
//
// 析构逐台 releaseLock(lock) 后锁随本对象一起亡，所有 weak 过期：未获 / 他占的设备谓词
// 不匹配，不会误伤别的模块，部分加锁失败时也能安全收尾。任何出口（早退 / 失败 / 取消 /
// 协程帧销毁）都自动释放并销毁锁。
//
// 取锁句柄：协程把 locker.lock() 传给 RunAwaiter（→ Device::start 鉴权）。锁不外泄给
// RUNManager——手动 stop 走 DeviceCoro::cancel（取消桥已随断联连坐处决，promise 不再登记锁）。
// ============================================================
template <typename... Devs>
class Locker
{
public:
    explicit Locker(Devs &...devs)
        : lock_(std::make_shared<DeviceLock>()), devs_(devs...)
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
    DeviceLockPtr lock_; // 本 run 独有，唯一强引用；设备 / promise 皆 weak 观测
    std::tuple<Devs &...> devs_;
    bool ok_ = false;
};
