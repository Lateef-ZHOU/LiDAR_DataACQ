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
// **取消桥复活，但改由锁自己带回调**（2026-07-17 用户裁；原桥于 2026-07-14 三层分离时
// 随断联连坐一并处决 [registerSuspend / requestCancel / onCancel_ 死代码化删除]，因当时
// "设备断联 → 唤醒挂起协程"的触发源消失）。今触发源回来了——**设备主动扔锁**
// （onConnectionChanged 断开级联 / ~Device 兜底）需要让协程知道，故锁自带一个回调：
//   · 回调 = 协程 promise 的 **lambdaA**（const 成员闭包，内容就是调它的可变槽 lambdaB）；
//   · Locker 构造时塞进来，DeviceBase::releaseLock 摘出本锁后调它；
//   · 协程遂**不必持设备句柄**（"我不想让协程对象也参与到设备操作"[用户]）——它只握一个
//     盲调用的 std::function，由等待器每次挂起前填成 {dev.stop()}。
// 这正是 dispatch_ + run_ 的同一套路：**const 闭包一次注册永不换手，只换它读的可变槽**。
// 协程取消现有两源：手动 stop（DeviceCoro::cancel）+ 设备扔锁（本回调）；看门狗超时不再
// 是取消源——它改作**超时重发**（见 DeviceBase 的 onPreStart 注 / DeviceRunner TODO）。
// ============================================================
class DeviceLock
{
public:
    // onReleased = 持有者给的"锁被设备扔了"通知口（协程的 lambdaA）；裸路径可传空。
    explicit DeviceLock(std::function<void()> onReleased) : onReleased_(std::move(onReleased)) {}
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;

    // 通知持有者。空回调 = 无人关心，no-op。
    void notifyReleased() const
    {
        if (onReleased_)
            onReleased_();
    }

private:
    const std::function<void()> onReleased_; // 协程的 lambdaA（const：一次注册，永不换手）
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
template <typename HandleT, typename MetaT> class DeviceCore; // 前向声明：friend 白名单用

class DeviceBase : public QObject
{
public:
    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar) {}

    // 锁态兜底就住这儿（用户裁："releaseLock 不包含虚函数吧，那可以把 releaseLock 放到
    // 基类"）——锁是本层的成员，本层收，不必劳动 ~Device。**本口无虚调用**故析构期安全：
    // 摘出 + 叫回调，回调是协程给的、打到别处去（真打回本设备就是 stop()，但那时协程早
    // 已先亡 [~RUNManager 协程成员先于设备析构] → promote 得空 → 静默）。
    ~DeviceBase() override { releaseLock(); }

    // 加锁（严格口径：lockMatches + 设备已连）。实现见类外。
    [[nodiscard]] bool tryLock(const DeviceLockPtr &lock);

    // 归还锁（**验证版**，唯一调用方 = ~Locker：协程出口）。实现见类外。
    void releaseLock(const DeviceLockPtr &lock) noexcept;

    // 停当前 run / 取消挂起协程（公开纯虚，无皮；四口词汇——Device 的 stop 对位 Session/
    // Handle 的 stop。Device<H,M> 私有 override 成 finishRun()（收 run 兼递交空成果），调用方持 DeviceBase*，
    // 访问控制只看静态类型，私有 override 不挡道）。
    virtual void stop() noexcept = 0;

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
    template <typename H, typename M> friend class DeviceCore;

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

// 归还锁（验证版）── ① 宽松口径 lockMatches 校验（不查就绪——收尾清理也要能跑）；
// ② 委托无验证版。唯一调用方 = ~Locker（协程出口，此刻协程已被唤醒/取消——回调打进去
// 是 no-op：cancelFn_ 一次性、finishRun 也一次性，双双打空）。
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
        p->notifyReleased(); // 锁 → lambdaA → lambdaB → 收协程当前的 run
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
//     onPreStart/onPostStop 里发；见其注 + TODO。）**收集/判齐是官邸虚函数 onRX 的职责**（删减令：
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
//        **递交只在主线程**（finishRun [主]）。官邸收集缓冲 [仅 worker]，半截残留由
//        **needInit 原子位**清（主线程只置位，worker 自己看见自己清——见 RunState / onInit）。
//
// ── 数据流（两态：run_ 空 = idle / 非空 = 收集中；本层 dispatch_ 即 handle_ 的 onData
//    [ctor 注入]——与 Handle::dispatch_ 同构，收到字节过官邸 onRX 政策）────────────────
//   主线程（上半 start 鉴权 + 上表）→ startRun：**onPreStart（外围就位）→ RunState 原子上架**
//   worker 拿到包 → dispatch_ **读** run_（空 = idle 丢）+ promote 其 meta（过期 = 协程已亡，
//   丢）→ 官邸虚 onRX(raw, meta) 裁决：Decode = **官邸就地 consume 完**（帧与 meta 都在它手里，
//   直投自家处理器）→ dispatch_ **就地 exchange 独占摘出**（立刻清槽止喂 + 定谁赢）+ 连 rs 带
//   成果投回主线程 finishRun 递交（虚——上半停表后落回本层碎片）；Drop = 继续收；Reject = 回发
//   send；exit = 投 finishRun()（预留）
//   finishRun (主) → **exchange 读+清（one-shot 唯一来源）** → onPostStop（外围撤除）→ onDone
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
        // 正常断开级联（用户裁：正常断开 Device 必清 run + 锁）：监听 handle 的
        // connectionChanged(false)——**只在主动断开/析构时发**（瞬时掉线由 Handle 内部静默
        // 重连、不发 false，对上透明对瞬时掉线仍成立；数据断流卡在重连由看门狗兜底，两者
        // 互补）。虚派发信号，具体 HandleT moc 兑现；AutoConnection worker→主自动 queued，
        // 槽落主线程碰状态机/锁安全。PMF + receiver=this：this 亡连接亡。
        QObject::connect(&handle_, &HandleT::connectionChanged, this, &DeviceCore::onConnectionChanged);
    }

    // 析构纪律：停 Handle 的 I/O worker 并 join（幂等：停机票 + breakLoop + wait——四十三
    // 续合并后 Handle 自己就是连接主体，stop 即唯一停机通道）。必须在本层成员析构之前
    // join：否则仍在跑的 worker 线程可能回调 dispatch_/sink 闭包，对半毁对象取成员（UAF）。
    // **run 态兜底就在本层**（用户裁：~Device 里那两行各归其位——锁归 ~DeviceBase[无虚调用，
    // 锁是它的成员]，收 run 归本层[finishRun 是本层的口]）。次序：先收 run 再 join——收 run
    // 时连接仍在架，onPostStop 的停机命令**理论上**发得出去；但那时上半与官邸都已半毁，
    // onPostStop 虚调用退化空体，**实际发不出**（已记账，见 onPostStop 注）。
    ~DeviceCore() override
    {
        finishRun();
        handle_.stop();
    }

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
    // 自成的报文 [用户]）。现激活点 = dispatch_ 的 Reject 支；启动/停机命令改由下一级派生类
    // 在 onPreStart/onPostStop 里经本口发（TODO——原 startRun/finishRun 的硬编码下发已撤）。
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
    // finishRun 的命令下发已撤（基类不硬编码 onStart/onStop [用户]）；留作下一级派生类在
    // onPreStart/onPostStop 里发命令组的出口（TODO）。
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
    // （lockMatches + 下级就绪 [handle.isOpen]；lock 为空即裸路径）。**启动命令与看门狗都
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
    // **非纯虚、默认空体**：~Device 兜底会调 finishRun → onPostStop，那时官邸已半毁——纯虚
    //   在此 = **purecall 崩溃**（与原 buildStopCommand"在此会退化到默认空"同一判例）。
    //
    // **消费 = TODO**：基类**不硬编码**启动/停机命令（"我们不打算在 DeviceBase 层提供 onStart
    //   和 onStop 的直接实现，这是一种硬编码"[用户]）——下一级的看门狗/命令派生类用这两口发
    //   启动/停机命令 + 起停看门狗，数据从形参 meta 里取（用户提议"**把数据藏在 Meta 中**"：
    //   免去子类与基类的复杂状态同步，也不必级联回调——借的是当年 Collector 的哲学）。
    //   **在钩子接好之前启动/停机命令实际无人发送**（原"停机命令数据化 → ~Device 半毁期照发
    //   保真"的红利亦失效——半毁期虚调用退化空体，那条路不复存在）。
    // **onPreStart 返回"备好了没"**（用户裁）：下一级派生类在此发启动命令——**发不出去基本
    //   就是设备没连接**，返 false 即 startRun 不上架。这把"设备是否打开"从**代码检查**变成
    //   了**执行依赖**（startRun 原先那道 handle_.isOpen() 遂删——它问的那个问题，发送本身
    //   会答）。也给"onPreStart 必须先于上架"补了个硬理由：**上架依赖它成功**，不再只是对称。
    //   默认 true = 没有外围要备（三官邸现状）。
    [[nodiscard]] virtual bool onPreStart(const std::shared_ptr<const MetaT> & /*meta*/) { return true; }
    virtual void onPostStop(const std::shared_ptr<const MetaT> & /*meta*/) {}

    // ══ run 状态机碎片（四十续："startRun / clearRun / finishRun 拆分放进 protected
    // 域，继承类通过这些碎片重新实现"——供上半 Device 组装，protected 即层内私有）══

    // 一次 run 的状态**一体**（用户令："想办法把 cachedMeta_ 和 onData 封装在一起"）：
    //   原子槽的载荷。**为何合体（真 bug 的根治）**：原先 cachedMeta_ [原子] 与 onDone_
    //   [仅主] 是两份账，"下架"与"摘出 meta/恢复器"遂成两步——判齐支先 store({}) 再 hop，
    //   finishRun 里的 promote 必然摘空 → **consumeData 的 meta 恒为 null，官邸首句判空即
    //   把每一帧都静默丢掉，整条处理/落盘管线根本不响**（2026-07-16 用户抓出）。合体后
    //   摘出 = 一次 exchange，meta 随状态过江，这个洞结构性消失。
    //   meta 仍取 weak：**只表达所有权**（原件归 Awaiter，本层不持有），**不是活性检查**——
    //   **不变量：槽里有 rs ⟹ 其 meta 必可 promote**（用户裁"不存在 rs 或者 meta 死了的情况"）。
    //   因为 DeviceCoro 的 cancel-before-destroy 铁律保证协程销毁前必先 cancel → 收 run → 摘空
    //   槽；故 Awaiter 亡时槽早已空，"promote 失败"这条路走不到。dispatch_ 遂**只判 rs**。
    struct RunState
    {
        RunState(std::weak_ptr<const MetaT> m, DoneFn d) : meta(std::move(m)), onDone(std::move(d)) {}

        std::weak_ptr<const MetaT> meta; // 判齐参照 + 交付出处（原件在 Awaiter；rs 在则必可 promote）
        DoneFn onDone;                   // one-shot 恢复器
        // [跨线程：原子] **该重来了**（用户裁："初始化其内部结果需要原子化操作……加个原子
        //   Bool 位 needInit，worker 看到后就会自动初始化的，**不用我们帮他处理复杂事了**"）：
        //   置位者 = 主线程（新 run 的构造 / 重发的 requestInit）；**清位与动作全在 worker**
        //   （dispatch_ exchange 到 true 即派发 onInit 给官邸）——主线程只置个原子位，不越线
        //   去碰官邸那个 [仅 worker] 的缓冲。
        //   **它取代了官邸原先的 run 身份戳**（拿 meta 对象地址比对"是不是老 run"）：那套
        //   **检测不出重发**（重发时 meta 是同一个对象），而本位置一次就是一次。
        std::atomic<bool> needInit{true}; // 新 run 天生就该初始化一次
    };
    using RunStatePtr = std::shared_ptr<RunState>;

    // 碎片① 启动一次 run [主]。同一时刻只有一个 run 在飞（单调度）——正在飞时调，旧 run
    // 被静默顶替（官邸缓冲的旧残留由新 run 的 needInit 置位清——见 RunState / onInit）。
    // 两个动作，次序即语义：**先 onPreStart（外围就位）、后原子上架（run 才算活）**——钩子
    // 窗口包住 run 窗口；且**上架依赖 onPreStart 成功**（它返 false 就不上架）。
    // **原那道 handle_.isOpen() 已删**（用户裁）：设备没打开的表现就是 onPreStart 里的命令
    // 发不出去 → 返 false → 不上架——**代码检查变成执行依赖**。（上半 start 的 canEngage 里
    // 那道 deviceIsOpen 仍在，本层这道本就是第二道。）
    // **启动命令不在此发**（commands / stopCommands 形参与其 send 已删——基类不硬编码
    // onStart/onStop [用户]；改由下一级派生类在 onPreStart 里发，见其注 + TODO）。
    // 顺带记账：命令若在 onPreStart 里发，则"发出"早于"上架"——从 send 返回到 store 之间设备
    // 若已回包，会被 dispatch_ 的 idle 门丢掉。窗口 = 纳秒级（设备响应至少一个往返），实际
    // 不可达；换来的是"外围先就位"这条结构性质。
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

    // 碎片② **收本轮 run**（唯一虚碎片，[主]——收 run 必须捎带停表而表住上半，运行期动态分派
    //   到上半 override [停表 + 调回本层实体]）：判齐递交、取消、看门狗超时、断联级联、
    //   ~Device 兜底——**全打这一个口**（原 stopRun 并入；形参 result 默认 nullptr = 取消口）。
    //
    // **本口自己就是 one-shot 的**：读+清由自家一次 `run_.exchange({})` 完成——谁抢到谁递交，
    //   抢空即 no-op。这正是"finishRun 不适合接受 RunStatePtr"的由来：rs 若由调用方读好递进来，
    //   **它就是第二份账**（调用方早读的 rs 与槽的真实状态可能已不一致），one-shot 就得再靠票据
    //   兜——两份账的老病。**槽本身即唯一的账，exchange 是它唯一的仲裁点。**
    //   代价（用户知情放行："如果没办法继续优化的话就这样。**还有子类兜底，可以放心**"）：判齐支
    //   只能投 QueuedConnection、**清槽推迟到主线程执行本口**，其间已判齐的 run 仍受喂——喂进去
    //   的字节由**下个 run 的 needInit 置位**在其首包清掉，那就是"子类兜底"。
    //   曾试 BlockingQueuedConnection 逼它立刻清 → **硬死锁**：worker 阻塞等主，而主线程若正在
    //   handle_.stop() 的 QThread::wait() 里，wait 不泵事件、该调用永不被处理 → 双方互等、app 挂死。
    //   releaseLock 不进这条路——锁层与停机解耦（锁态兜底在 ~Device 与本口并肩收口）。
    //
    //   · 摘到空 = 没 run 可收（空闲兜底 / 二次收尾 / 已被另一方抢先）：全程 no-op。
    //     "有 run 在飞"的真值就是摘出物非空。
    //   · **次序即语义**：先清槽、再 onPostStop（run 已死，外围才撤——窗口包含性，见其注）、
    //     再 onDone（**外围撤在 resume 之前**：停机命令要赶在协程可能立刻 co_await 新 run 之前）。
    //   · **成果只交协程**：数据链路钩子 consumeData 已删——判齐当场官邸 onRX 自己就 consume
    //     了（它手里既有帧也有 meta），投递管线少一次线程跳（worker 直发，不经主线程转手）。
    //   · 恢复器 one-shot：谁重复调都幂等（第二道保险，第一道是本口的 exchange）。
    // **本口已非虚**（用户裁"finishRun 应该不能是虚函数，没有需要子类去重写的"——如今成立：
    //   停表迁进了 onPostStop，上半 Device 遂不必再 override 本口）。**不带锁版**（"不带锁的
    //   版本进private"[用户]）：调用面确已只剩本层内部——dispatch_ 判齐支 / stop() /
    //   ~DeviceCore 兜底 / 上方带锁校验的 finishRun(lock)。
    //   TODO: 形式上仍摆在 protected 域（与 startRun 等碎片同处）；连同 startRun / RunState
    //   一起降私有是纯搬家，待本层分区重排时一并做——currentMeta 须留 protected（上半重发要它）。
    void finishRun(FramePtr result = nullptr)
    {
        const RunStatePtr rs = run_.exchange({}); // 读 + 清（原子）——one-shot 的唯一来源
        if (!rs)
            return;
        onPostStop(rs->meta.lock()); // 下架**之后**：run 已结束，外围才撤（且先于 resume）
        if (rs->onDone)
            rs->onDone(result);
    }

    // [主] 当前 run 的 meta（空 = idle）——上半重发用（看门狗到点要拿它重发 + 判"run 还在不在"）。
    [[nodiscard]] std::shared_ptr<const MetaT> currentMeta() const
    {
        const RunStatePtr rs = run_.load();
        return rs ? rs->meta.lock() : nullptr;
    }

    // [任意线程] 请官邸重来一次：**只置原子位**，清位与实际初始化都由 worker 自己在下一包
    //   时做（见 dispatch_）。消费者 = 上半的重发（看门狗到点）。空闲即 no-op。
    void requestInit()
    {
        if (const RunStatePtr rs = run_.load())
            rs->needInit.store(true);
    }

private:
    // 层级不变量：Device 运行的前提是 Handle 已激活（上级 start 判下级就绪；DeviceBase
    // 私有虚——覆写私有虚合法，锁骨架经此够到模板层）。
    [[nodiscard]] bool deviceIsOpen() const noexcept override { return handle_.isOpen(); }

    // DeviceBase 公开纯虚的落地（调用方持 DeviceBase*——协程的盲调用闭包即打这儿；私有
    // override 不挡道，访问控制只看静态类型）：外部取消 = 收 run，不带锁校验。
    void stop() noexcept override { finishRun(); }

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
    //   **meta 递 shared_ptr 原物，不代客解引用**（铁律 [用户]——判空/解引用全归使用端；
    //   dispatch_ 的 promote 判空是它自家的 idle/协程已亡门，不是替官邸做的判断）。
    [[nodiscard]] virtual RXRuling onRX(const QByteArray &raw,
                                        const std::shared_ptr<const MetaT> &meta) = 0;

    // [worker] **重来一次**：清掉半截收集结果，让本 run 从头收（默认空 = 没有半截结果可清
    //   ——Sqaf 的 angle_ 是物理状态非半截结果，跨 run 持续跟踪本就该留；Sleep 无缓冲）。
    //   触发：dispatch_ 见 needInit 置位即派发——**新 run 首包**（原"官邸拿 meta 地址做身份戳
    //   自清"的继任，那套检测不出重发）+ **重发之后的首包**。全程在 worker，与 onRX 同线程
    //   ⇒ 碰同一个缓冲天然无竞争，主线程只在别处置个原子位。
    virtual void onInit(const std::shared_ptr<const MetaT> & /*meta*/) {}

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
    //   直落于此）。与 Handle::dispatch_ 如出一辙，动作按 Device 所在层适配：**上来就读**
    //   run_（空 = idle 丢包；**只判 rs**——rs 在则其 meta 必在）+ 就地 promote 其 meta 喂官邸
    //   虚 onRX 裁决 → RXRuling 派发：
    //   · Decode：判齐成品——**官邸 onRX 里已就地 consume 完**（它手里既有帧也有 meta），
    //     本支只管收 run：**就地 exchange 独占摘出**（清槽必须立刻，否则 worker 下一包进来槽
    //     还在、已判齐的 run 会继续受喂 [用户]）+ 连 rs 带成果投回主线程 finishRun 递交（虚
    //     分派：上半停表后落回本层碎片）。原先"先 store({}) 下架、finishRun 再 promote meta
    //     必摘空、consumeData 恒收 null 而丢帧"的洞——随 consumeData 删除、meta 交付点前移
    //     onRX 而消失；
    //   · Reject：回发响应——worker→主投递，直调自家 send（过本层 onTX 裁决下行；载荷自持
    //     = 官邸 onRX 组好的应答帧，值捕保活）；
    //   · Drop：继续收 / 纯副作用支（半帧未齐 / 不认识的种类）；
    //   · exit：本帧裁定收 run——投递主线程 finishRun()（对仗 Handle exit→stop，Device 的"停"
    //     = 收 run；worker 不自碰递交 [仅主]。现无官邸产出，预留形制）。
    //   取消/超时与本包判齐赛跑：**两个摘出点同用 exchange**，谁抢到谁递交、另一方摘空即
    //   finishRun 首句返回——一份账、一个仲裁点。**声明必须先于 handle_**（成员按声明序初始化，
    //   ctor 把本闭包转交 Handle 当 onData）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        const RunStatePtr rs = run_.load(); // 读：只为给 onRX 拿 meta（不独占，到 Decode 时可能已过期）
        if (!rs)
            return; // idle：无 run 在飞。**只判 rs**——rs 在则其 meta 必在（见 RunState 注）
        const auto meta = rs->meta.lock();
        if (rs->needInit.exchange(false)) // 该重来了（新 run 天生置位 / 重发 requestInit 置位）
            onInit(meta);                 // **worker 自己看见、自己做**——主线程只置位，不越线
        RXRuling r = onRX(raw, meta);      // 递 shared_ptr 原物——**不代客解引用**（铁律 [用户]）
        switch (r.act)
        {
        case RXRuling::Decode:
            // **本支不清槽**：读+清+递交是 finishRun 一次 exchange 的整体动作（one-shot 住在
            // 那里，见其注）。代价：清槽推迟到主线程执行 finishRun，其间已判齐的 run 仍受喂
            // ——**靠下个 run 的 needInit 置位兜底**（其首包即清缓冲）[用户裁：
            // "还有子类兜底，可以放心"]。逼它立刻清只能 BlockingQueuedConnection，而那会与
            // handle_.stop() 的 QThread::wait() 互等、硬死锁（见 finishRun 注）。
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
    // 与 onDone_ 单槽**合一** [用户令]，载荷见 RunState）：**本槽即唯一的一份账**。只两个动作
    // 点：startRun 上架 [主]（onPreStart 之后）；**finishRun 一次 `exchange({})` 读+清+递交**
    // [主]——谁抢到谁递交、抢空即 no-op，one-shot 就住在这次 exchange 里。dispatch_ [worker]
    // 只 **load 观测、不清槽**（只为给 onRX 取 meta；清槽推迟到主线程执行 finishRun，其间的
    // 受喂由下个 run 的 needInit 置位兜底——见 finishRun 注）。
    // 内层 meta 仍 weak：只表达所有权，非活性检查（rs 在则必可 promote——见 RunState 注）。
    // MSVC atomic<shared_ptr> 自旋锁实现（非 lock-free），每包一次 load + refcount ±1，
    // 纳秒级——测不出。
    // （原 stopCommands_ 已随"基类不硬编码 onStart/onStop"[用户] 处决——主动知识不再落地
    //   本层；停机命令改由下一级派生类在 onPostStop 里发 [TODO，见其注]。）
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
        // （断开级联的接线已上移 DeviceCore——它只要 finishRun + 无验证 releaseLock，
        //   两样在那一层都够得到。）
        QObject::connect(&watchdog_, &QTimer::timeout, this, &Device::onWatchdogTimeout);
    }

    // （~Device 已消亡：那两行各归其位——**扔锁归 ~DeviceBase**［锁是它的成员，且本口无虚
    //   调用，析构期安全 —— 用户裁］、**收 run 归 ~DeviceCore**［finishRun 是那层的口］。）

    // ── 主动知识公开口（虚 = 族基通路 [实现在官邸]；纯函数纪律不变：同 meta 同输出）──
    //    消费者 = 本层的 onPreStart / onPostStop —— **形参 meta 由 onPreStart 带来**（用户裁：
    //    "调用这俩的时候……meta 参数还没有入栈，所以解法仍然是 preStart 里加 Meta 参数，
    //    告诉派生类：基于此参数的采集即将入站开采"）。
    // 一次运行的启动命令。
    [[nodiscard]] virtual QList<QByteArray> buildCommands(const MetaT &meta) const = 0;
    // 设备级中止命令（默认无——DAQ 无 abort 协议）。"如何停这台设备"是设备自身属性，
    // 不随 run 走（故无 meta 形参）。
    [[nodiscard]] virtual QList<QByteArray> buildStopCommand() const { return {}; }
    // 重发节拍 ms（看门狗表长）。
    [[nodiscard]] virtual int expectedDurationMs(const MetaT &meta) const = 0;

private:
    // [主] **外围就位**：发启动命令 + 起表。返回"备好了没"——**发不出去基本就是设备没连接**，
    //   返 false 即下半不上架（"从代码检查变成执行依赖"[用户]）。
    //   次序：先发命令再起表——表是给这条命令计时的。
    [[nodiscard]] bool onPreStart(const std::shared_ptr<const MetaT> &meta) override
    {
        if (!this->send(buildCommands(*meta))) // 谁解引用谁判空：meta 由下半 startRun 判过
            return false;
        watchdog_.start(expectedDurationMs(*meta));
        return true;
    }

    // [主] **外围撤除**：停表 + 发停机命令（run 已收，此刻发才不会打扰新 run）。
    //   ~DeviceCore 兜底路径上本口退化空体（官邸已半毁）——那时发不出停机命令，已记账。
    void onPostStop(const std::shared_ptr<const MetaT> & /*meta*/) override
    {
        watchdog_.stop();
        this->send(buildStopCommand());
    }

    // [主] 看门狗到点 = **失败重发**（用户裁："onWatchdogTimeout 当然是失败重发了"——不是
    //   超时失败。重试权由此从协程体回到设备层：同一个 run、同一个 meta 继续跑）。
    //   摘出当前 meta 判空（空 = run 已收，本次到点作废）→ 请官邸重来 → 重发。
    //   **"请官邸重来"只是置个原子位**（needInit）：官邸的缓冲是 [仅 worker] 的，本口在 [主]
    //   ——直接调虚函数去清就是数据竞争。置位后 worker 下一包自己看见、自己清（见下半
    //   dispatch_ / onInit）。"不用我们帮他处理复杂事"[用户]。
    void onWatchdogTimeout()
    {
        const auto meta = this->currentMeta();
        if (!meta)
            return;             // run 已收：本次到点作废，不重发
        this->requestInit();    // 置位：worker 下一包自清半截结果，本 run 从头收
        onPreStart(meta);        // 重发 + 重新起表（**发失败也照样起表**：下一拍再试 → 自愈）
    }

    // [仅主] 重发看门狗：单发；onPreStart 起表（表长 = expectedDurationMs）、onPostStop 停表
    // ——**表的起停全在那两口里**，故 finishRun 不再需要本层 override（用户要的"finishRun
    // 不是虚函数"由此成立，见下半 finishRun 注）。
    QTimer watchdog_;
};

// 具体设备（SerialDevice / PcapDevice / SleepDevice）连同各自的 Session / Handle
// 定义在各自的 <XxxDevice.h> 里——Session 形态不对齐，经 Device 二次封装才对齐。

// ============================================================
// Locker — per-run 锁的所有者 + 一组设备的 RAII 加锁/释放（层级在 Device/DeviceLock 之上）
//
// 协程顶部 `Locker locker(co_await LockCallback{}, ptz_, daq_, sleep_);`：构造即现场 new 一把
// DeviceLock（本 run 独有，不复用持久锁）并把**协程的锁回调**（lambdaA）装进去，再逐台
// tryLock（&& 折叠，任一失败短路）；operator bool 报是否全部加锁成功，协程一行
// `if (!locker) co_return` 即可。锁的唯一强引用在本对象，设备以 weak 观测。
// （回调为何要 `co_await` 取：lambdaA 是 promise 的成员，而**协程体够不到自己的 promise**
//  ——LockCallback 是个不挂起的小等待器，只为把它取出来，见 DeviceCoro.h。）
//
// 析构逐台 releaseLock(lock) 后锁随本对象一起亡，所有 weak 过期：未获 / 他占的设备谓词
// 不匹配，不会误伤别的模块，部分加锁失败时也能安全收尾。任何出口（早退 / 失败 / 取消 /
// 协程帧销毁）都自动释放并销毁锁。
//
// 取锁句柄：协程把 locker.lock() 传给 RunAwaiter（→ Device::start 鉴权）。锁不外泄给
// RUNManager——手动 stop 走 DeviceCoro::cancel；设备扔锁走锁自带的回调（见 DeviceLock 注）。
// ============================================================
template <typename... Devs>
class Locker
{
public:
    // onReleased = 协程的锁回调（lambdaA）——装进本 run 独有的那把锁；裸调用方可传 {}。
    explicit Locker(std::function<void()> onReleased, Devs &...devs)
        : lock_(std::make_shared<DeviceLock>(std::move(onReleased))), devs_(devs...)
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
