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
#include "Device/HandleBase.h" // Handle<> / DataCallback（RXRuling·TXRuling 现只 Handle 层用；帧词汇裸值化后本层 onRX 返 QByteArray [三十五裁]）

// ============================================================
// 回调形制总纲（三十八裁：UniqueFn 类处决——"设计有问题，UniqueFn 走偏门了，不可拷贝反而
// 让事情难起来"[用户重诊十七裁：**罪不在拷贝，在"态住闭包私产"**]）
//
// 史：十七裁案发时闭包按值捕 h、exchange 自家私产——拷贝闭包即拷贝 one-shot 态，遂立
// UniqueFn 禁拷贝封印（皮即封印）。二十九裁把态迁进槽（h_/take）后闭包只捕 this：拷贝只拷
// 指针、exchange 打同一个槽——**one-shot 由槽仲裁，与份数无关**，封印失役。三十八裁回归
// std::function；防"拷出函数再包新 shared 伪造第二身份"从"类型不可能"降"没人这么写"
// （one-shot 已有槽担保、身份已有 shared 控制块担保——主动弃守，形制核账那道门随案翻）。
// 存活性纪律不变（归属定型 [三十二裁]）：**闭包捕 this 者，强引用唯一住 this 的直系持有
// 面，存储/下发一律 weak，消费端 promote-or-silence**——壳管寿命与身份，不管拷贝。
// ============================================================

// ============================================================
// DeviceLock — 模块级排他令牌**类型** = 取消闭包本体（三十三裁：原 DeviceLock 空壳
// 处决——"DeviceLock 本身就是空壳，onReleased_ 是不是可以代替它的位置"[用户]。原类仅两职：
// identity 令牌 + 取消桥——而 cancel_ 本体两者兼备：一帧一只 [identity = shared_ptr 控制块]、
// 寿命 = 帧 [weak 过期即野蛮释放现成]、内容 = 取消 [桥即本体]。壳拆后设备端 weak 链**双级缩
// 单级**，每帧省一次堆分配。三十八裁底型 UniqueFn→std::function：identity 与寿命都在 shared
// 壳上，与可拷性无关。）
//
// 形制：每帧一把（promise NSDMI 出生自造 cancel_——令牌即它，无第二份额 [三十六裁幕僚
// 解散：原 locker_ 持的强份额是复份]），名下多台设备 weak 观测同一把（单轴 = GMB + DAQ
// 共享——TryLock 递名单、promise::acquire 逐台试锁 [三十/三十六裁]）；promise::release
// 逐台归还（final_suspend 早放），帧亡令牌亡、所有 weak 过期（lockMatches 把 expired 当
// 空闲——野蛮释放二线兜底 [三十六裁复归]）。
// 身份即 shared 控制块（可拷性无关）⇒ object identity 即权限如故。
//
// 取消桥（2026-07-17 复活；三十三裁**桥壳合一**）：**设备主动扔锁**（onConnectionChanged
// 断开级联 / ~Device 兜底）需要让协程知道——releaseLock 摘出弱份额 promote **直调**（打的
// 就是 cancel_：排空登记值槽 finishAwait_ → 收协程当前的等待；协程亡则 promote 空，通知
// 结构性静默）。协程**不必持设备句柄**（"我不想让协程对象也参与到设备操作"[用户]）。
// 协程取消两源：手动 stop（持有者协程槽 reset → ~DeviceCoro）+ 设备扔锁（本桥）；看门狗
// 超时不再是取消源——它改作**超时重发**（见 Device::onWatchdogTimeout）。
// ============================================================
// ·补正名（用户："lock_ 跟这个在名字上都看不出关系"）：别名落在**类型**不落指针——指针层
// 就地拼写 shared_ptr<DeviceLock> / weak_ptr<DeviceLock>，包装层数不藏别名 [两态持有面]。
using DeviceLock = std::function<void()>;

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
// ── NVI 纪律（全栈基类统一）──：protected **数据**只放 const（statusBar_）；锁谓词二口
// protected 供血脉直用（三十四裁 friend 白名单退役——"前向声明删除，它要用到的函数给它
// protected 就行"[用户]），lock_ 本体独私有——放宽的只是"问"不是"改"。
//
// QObject：本基类即承载 QObject，使 QObject ← DeviceBase ← DeviceCore<H,M> 成一条直线
// （invokeMethod / connect 都靠它）。本层无自有 signals/slots，不需 Q_OBJECT。
//
// 鉴权——对外只有两种口径，共用锁谓词 lockMatches(p)=空闲 OR 锁匹配：
//   ① 严格（tryLock / DeviceCore::start）= lockMatches + 下级就绪（onPreLock→handle.isOpen）
//   ② 宽松（releaseLock）= lockMatches（不查就绪，收尾清理也要能跑）
//   · 空闲时任何锁（含 null）都过 lockMatches —— release 是 no-op，无害。
//   · 设备被 A 占用时 B（或 null）过不了 —— 跨模块 kill 天然失效。
// ============================================================
class DeviceBase : public QObject
{
public:
    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar) {}

    // 锁态兜底就住这儿（用户裁："releaseLock 放基类"）——锁是本层的成员，本层收，不必劳动
    // ~Device。析构期安全核账（三十八裁修订：releaseLock 现含 onLockReleased 虚调用）：析构
    // 期虚派发退化本基类默认空体——非 purecall、只是撤除静默跳过 [已记账]；随后叫的锁回调
    // 打到别处去，协程早已先亡 [~RUNManager 协程成员先于设备析构] → 闭包已空 → 静默。
    ~DeviceBase() override { releaseLock(); }

    // 加锁（严格口径：lockMatches + 设备已连）。实现见类外。
    [[nodiscard]] bool tryLock(const std::shared_ptr<DeviceLock> &lock);

    // 归还锁（**验证版**，唯一调用方 = 协程 promise::release [三十六裁幕僚解散]——
    // final_suspend 早放的唯一显式释放点）。实现见类外。
    void releaseLock(const std::shared_ptr<DeviceLock> &lock) noexcept;

    // （原公开纯虚 stop() 已删——协程改握类型擦除闭包，共同基类的虚口失去存在理由；
    //   三十八裁后收 run 更无口可言：取消 = 析构，设备端零收尾动作。）
    // （成果的处理/保存链路已前移官邸 onRX：判齐当场就地 consume——协程零投帧动作。）

protected:
    // 归还锁（**无验证版**——"释放锁是 Device 的权利，开一个无验证版本的 releaseLock 给
    // Core"[用户裁]）：设备**自己**扔锁时走它（DeviceCore 的断开级联 / ~Device 兜底）。
    // 实现见类外。
    void releaseLock() noexcept;

    // 唯一 protected **数据**成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

    // ── 锁谓词二口（三十四裁自 private 升格——friend 白名单退役："前向声明删除，它要用到的
    //    函数给它 protected 就行"[用户]。代价核账：授权面从"仅中层 DeviceCore"[friend 不随
    //    继承传递] 放宽到全血脉 [protected 随继承传递]——但二口皆 const 只读谓词、lock_ 本体
    //    仍私有，放宽的只是"问"不是"改"）──
    // 锁谓词：自身未加锁（空闲）或锁匹配。releaseLock 直接用。
    // expired 即空闲——持有者猝死的**野蛮释放兜底**（三十裁·补立、三十一裁一度降三线、
    // 三十六裁幕僚解散后复归二线：令牌 = cancel_ 系 promise 成员，帧亡即亡——本谓词是
    // lock_ 的唯一读者，过期 ≡ 空，急清与缓过零功能差）。
    [[nodiscard]] bool lockMatches(const std::shared_ptr<DeviceLock> &p) const noexcept
    {
        return lock_.expired() || lock_.lock() == p;
    }
    // 严格谓词：锁验证 + 下级就绪。tryLock 与中层 DeviceCore::start 用。
    [[nodiscard]] bool canEngage(const std::shared_ptr<DeviceLock> &p) const noexcept
    {
        return lockMatches(p) && onPreLock();
    }

private:
    // （原 friend 白名单行已随三十四裁整体退役——它曾兼任 DeviceCore 的首次声明 [三十三裁·补]，
    //   两案同亡：中层要用的锁谓词升 protected，DeviceCore 的首个声明回归其定义处，"friend 自为
    //   首声明的 MSVC 忠实度"观察点随之销案。）

    // ── 私有虚可变点：由模板层 DeviceCore<H,M> 实现 ──
    // **加锁的前置钩子**（原名 deviceIsOpen——用户裁："语义是正确的，但不对称，它其实和
    // onPreStart 对称，那不妨改名 onPreLock"）：两口一个形状——"某件事即将开始，备好了没？"
    //   · onPreLock()      —— **锁**即将加上（本口，答案 = 下级就绪 [handle.isOpen]）
    //   · onPreStart(meta) —— **run** 即将开始（DeviceCore 的口，答案 = 启动命令发出去了没）
    // 层级不变量落在本口：上级加锁的前提是下级已激活。
    [[nodiscard]] virtual bool onPreLock() const noexcept = 0;

    // **放锁外围撤除钩子**（三十八裁"将就案"——run 停止改寿命协议后，取消路不再经设备调用
    // 链，停表/停机命令的取消侧发射点挂到放锁上：两件皆不吃 meta [停机命令是设备属性——用户
    // 旧裁]，锁段末端 = 协程收尾，final_suspend 同步撤、零延迟。正常判齐路的撤除仍在交付点
    // （dispatch_ 自投顺手撤）；重复撤幂等无害（停表 no-op / Hfnl 空停机表零发送 / Sqaf 对已
    // 停云台重发停无害）。析构期（~DeviceBase 兜底路）虚派发退化本默认空体——停机命令发不
    // 出，与原 onPostStop 析构账同款 [已记账]。（用户已记方向：看门狗与 onPreStart/onPostStop
    // 迁等待器——本钩子是迁移前的将就形。）
    virtual void onLockReleased() noexcept {}

    std::weak_ptr<DeviceLock> lock_; // 本设备的弱锁（identity 鉴权——令牌即 cancel_ 份额 [三十三裁]；
                                     // 指针包不可拷实体系法定流通形 [两态持有面]；绝不对外泄露）
};

// ============================================================
// DeviceBase — inline 实现
// ============================================================

// 加锁 ── 严格口径：canEngage（lockMatches + onPreLock）通过则持有锁。
// 失败（设备被他人占用 / 未连接）即返 false，不改变状态。
inline bool DeviceBase::tryLock(const std::shared_ptr<DeviceLock> &lock)
{
    if (!canEngage(lock))
        return false;
    lock_ = lock;
    return true;
}

// 归还锁（验证版）── ① 宽松口径 lockMatches 校验（不查就绪——收尾清理也要能跑）；
// ② 委托无验证版。唯一调用方 = 协程 promise::release（三十六裁幕僚解散；final_suspend
// 早放——释放触发的锁回调 promote 登记槽，过期/已注销即静默 [三十二裁弱存储]）。
inline void DeviceBase::releaseLock(const std::shared_ptr<DeviceLock> &lock) noexcept
{
    if (!lockMatches(lock))
        return;
    releaseLock();
}

// 归还锁（无验证版）── 三拍：① `exchange` 摘出（**摘出即防重入**：二次进来打空、回调链里
// 再回头调本口也 no-op）；② **外围撤除钩子**（三十八裁将就案——停表 + 停机命令，撤在通知/
// resume 之前 [窗口语义保持]；幂等无害）；③ promote **直调**令牌——令牌即 cancel_ 闭包本体
// （三十三裁桥壳合一），协程据此收掉它当前在等的那个 run（**盲调用**：本层不知道对面是谁）。
// 空锁 / 令牌已亡（协程先走）→ promote 得空 → 静默。
inline void DeviceBase::releaseLock() noexcept
{
    const auto lock = std::exchange(lock_, {}); // ① 摘出即防重入
    onLockReleased();                           // ② 外围撤除先于通知（三十八裁将就案）
    if (const auto fn = lock.lock())
        (*fn)(); // ③ 令牌即 cancel_：排空登记值槽 → 收协程当前的等待
}

// （原 one-shot 恢复器词汇 Resumer 已随三十八裁 RunState 弱持翻案整族退役——"让 RunState
//   本身也变成一个回调"[用户]：交付口即 RunState::operator()(QByteArray)，续体载体为其
//   resume_ 值槽 [仅主，exchange 即 one-shot 仲裁]，独立恢复器对象/shared-weak 递交仪式/
//   deliver 皆亡。十七裁始案与三十二裁归属定型全史见档案；载荷恒 const QByteArray 裸值
//   [三十五裁]，空帧 = 取消/断联/拒收。）

// ============================================================
// DeviceCore<HandleT, MetaT, RunT> — 设备模板层·下半：run 状态机件 + I/O 通路（垂直分工小分层；
// **RunT = 运行期参数类型**——2026-07-19 十九裁模板化，默认 QByteArray：基类对它**零消费**、
// 只住在 RunState 里"转一圈"交官邸 onRX，类型遂归官邸申告；**上交词汇不随斗形变**[二十裁]：
// 判齐口 onRX / 恢复器载荷恒 QByteArray（三十五裁裸值）——RunT 是官邸收集内政，管线词汇不动。
// 见 RunState::collector 注）
//
// 四十续（2026-07-15）看门狗内迁拆分：原 Device 一分为二——本类持 run 观测面（公开带锁一口
// start [造 rs、上弱桩、出借强份额——三十八裁] + 弱桩 run_）与 I/O 通路（handle_ / dispatch_ /
// 官邸虚 onRX——**返回成品帧的判齐口，无 TX 口**：Device 层 RXRuling/TXRuling 已删，见
// send/onRX 注）。上半 Device<H,M> 补 runner（看门狗 QTimer + 主动知识 build 三口 + 两钩子实现）。
// （原"公开带锁两口 + 私有 startRun/finishRun + CAS 摘槽 + RunState::deliver"编制已随三十八裁
// 弱持翻案整体退役——见 run_ 注。）
// **这俩类更像一个类**——继承只表达简单的垂直分工（小分
// 层），与 NVI 的大分层（跨模块契约）不同 [用户裁]；protected 即"层内私有"，NVI
// "protected 只放 const 数据"纪律于小分层内不适用（run_ 正是给上半裸读的）。
//
// ── 一次运行 = RunState{meta, 料斗, 交付槽, 续体值槽} ——**强引用唯一住等待器，设备弱桩
//    观测**（三十八裁弱持翻案；下段复辟史为 2026-07-16 设备强持时代的记录，机制已换轨）──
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
// ── 线程通信非对称（三十八裁弱持形）─────────────────────
//   worker → 主：invokeMethod **投弱不投强**（用户裁："不传递 shared_ptr 给 invokeMethod，
//                传 weak_ptr，让它自己在主线程锁句柄和交付"——递交不给 rs 续命）
//   主 → worker：atomic<weak_ptr<RunState>> 弱桩（worker 是 pcap_loop / 阻塞 read，一律无
//                事件循环，只能靠原子桩改变流水线行为）
//   推论：**rs 寿命即状态**（promote 得活 = 收集中，空/过期 = idle 丢包——"状态即数据"的
//        寿命化终形：等待器亡 → rs 亡 → 桩自动过期，**取消 = 析构、设备零参与**[用户：
//        "上层欲停设备不用再调设备指令，直接清除状态"]）。worker 每包 promote 出状态递官邸
//        onRX，局部强份额保活到本包处理完——"rs 短暂活过等待器"仅限本包 feeding 期
//        [用户：允许]，交付侧由主线程自 promote 把门。
//
// ── 数据流（本层 dispatch_ 即 handle_ 的 onData [ctor 注入]——与 Handle::dispatch_ 同构）──
//   主线程 start 鉴权 → onPreStart（外围就位）→ 造 rs 上弱桩、**强份额出借等待器**
//   worker 拿到包 → dispatch_ promote 弱桩（空 = idle 丢）→ 重启位判清斗（看门狗新斗信号）
//   → 官邸虚 onRX(raw, rs) 判齐：**空帧 = 未齐**（继续收）；**非空 = 齐**（官邸已就地
//   consume 投处理器）→ **先摘桩（止喂）后投弱递交**——次序即"先 exit 后 Decode"[用户]；
//   主线程收到 → promote-or-silence → onPostStop（外围撤除，先于恢复）→ (*rs)(frame)
//   （交付即恢复——one-shot 在 rs 续体值槽 exchange，**取消与交付同门仲裁**、皆 [仅主]，
//   原三写方 CAS 编舞整体退役）。
//
// ── 上抛通道 ─────────────────────────────
//   成果一门：RunState::operator()(QByteArray)——设备判齐投非空、取消路投空帧（等待器
//   onCanceled 直投，不经设备）。（瞬时断联仍对上透明：Session 断线重连内政化、不发
//   connectionChanged——数据断流卡在重连的在飞 run 由看门狗重发兜底。**主动断开**则由上半
//   Device 监听 connectionChanged(false) 扔锁——经取消桥收协程当前等待，run 随等待器亡
//   [用户裁，见 Device::onConnectionChanged]。）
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
    // （原恢复器份额递交词汇 [十七裁 Resumer → 三十七裁 DoneFn 清零] 已随三十八裁整族退役
    //   ——交付/续体一体收进 RunState 本身，见其注。）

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

    // （原 ~DeviceCore{ finishRun() } run 态兜底已随三十八裁退役——run 归等待器所有，设备亡
    //   时协程成员先于设备析构 [RUNManager 声明序]，rs 早亡、弱桩早过期，本层无账可兜；特殊
    //   成员回归零手写 [两态]。锁兜底仍在 ~DeviceBase::releaseLock。）
    //
    // **原 handle_.stop() 已删**（2026-07-17 用户裁："人家 handle 注销时会自己 stop 的，
    // 不应该由我们来替他做……**组合情况下不合适这样越界操作**"——具体 HandleT 的析构纪律
    // 就是 stop()，且那才是"对象完整期 join"的正确点位；本层替它做既越界又无效：本函数体
    // 已在派生类销毁之后，`onRX` 早已退化成纯虚，这一行护不住任何东西）。
    // **代价已由成员声明序结构性补上**：handle_ **声明在最后** ⇒ 销毁在最先 ⇒ ~HandleT 的
    // stop() 先 join，run_ / dispatch_ 才随后亡——原先 run_ 声明在 handle_ 之后（销毁反而
    // 更早），删掉那一行就会露出"worker 还在跑而 run_ 已亡"的 UAF 窗口。见成员声明序注。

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

    // 一次 run 的状态**一体 + 回调化**（三十八裁 [用户："Lock 本身是一个回调，这里启发我，
    //   让 RunState 本身也变成一个回调"]）：run 的全部家当 + 交付口同住一体——
    //   **run 令牌**，与锁令牌 cancel_ 完全同构（弱观测、promote-or-silence、寿命即状态）。
    //   **public 声明域**：等待器是 rs 的所有权人，须具名其型 [DeviceT::RunState]，且 start
    //   返回类型要在声明处看见它（返回类型不在 complete-class 语境）。
    // **五员定型**：meta（这次 run 是什么，shared 共持唯一事实源 [十六裁 const 定型照旧]）+
    //   collector（[仅 worker] 料斗，RunT 归官邸申告 [十九裁]）+ restart（看门狗新斗信号，
    //   [主写 worker 读] 原子位——"看门狗暂时加重启位"[用户裁将就案]）+ result（[仅主]
    //   交付槽，await_resume 经 rs 取）+ resume_（[仅主] 续体值槽——等待器装填，exchange
    //   即 one-shot 仲裁）。**不背等待器引用**：worker 在飞 promote 份额可令 rs 短暂活过
    //   等待器 [用户：feeding 期允许]，误交付由"投弱 + 槽已空"双门封死。
    //   （合体史 [2026-07-16 两份账真 bug] 与三员定型史见档案；deliver/onDone 已随弱持翻案
    //   退役——交付口即下方 operator()。）
    struct RunState
    {
        explicit RunState(std::shared_ptr<const MetaT> m) : meta(std::move(m)) {}

        // 判齐参照 + 交付出处。**shared 共持**（2026-07-17 用户裁："RunState 里的 MetaT
        //   不能是弱引用"；豁免②唯一存户——唯一事实源多方共持，真共享语义）。
        // **非空 = 构造期不变量**（start 门卫判过才构造）：读它的人零判空。
        const std::shared_ptr<const MetaT> meta;
        // [主写 worker 读] 看门狗**重启位**（三十八裁将就案 [用户三选一取此]——原"换新载体得
        // 新空斗"戏法随设备弃强引用死 [rs 归等待器，设备换不动]）：到点置位，worker 下一包
        // 见位清斗从头收——脏半截不入判齐。needInit 最小复活：一位、单产单销。
        std::atomic<bool> restart{false};
        // [仅 worker] **本 run 的运行期参数（原始数据料斗）**（2026-07-17 入住 RunState；
        //   十六裁去原子化 [worker 独占]；十九裁类型模板化 RunT 归官邸申告——基类零消费。
        //   **RunT 契约 = 默认构造即空斗**：空 = 该重来，空判/初始化全归官邸；**上交词汇不随
        //   斗形变**[二十裁；三十五裁裸值化]——判齐上交恒 QByteArray；看门狗经 restart 位清它
        //   [三十八裁：重发不换载体]。详史见档案。）
        RunT collector{};

        // [仅主] **交付槽**：operator() 判齐/取消时写入，等待器 await_resume 经 rs 取走。
        QByteArray result;

        // [仅主] **续体值槽**——run 令牌的"回调"半边（三十八裁 [用户："让 RunState 本身也
        //   变成一个回调……重写 operator(QByteArray)"]）：等待器启动成功后装填（内容 = 摘
        //   族根续体槽即 resume），交付/取消经下方 operator() **exchange 摘取即 one-shot 仲裁**
        //   （原三写方 CAS 编舞的继任——交付与取消皆 [仅主]，普通 exchange 足矣）。
        std::function<void()> resume_;

        // [仅主] **交付口一门**（deliver 的继任——"上传非空数据就存下来……上传空数据则直接
        //   恢复"[用户]）：空帧 = 取消/断联/拒收，非空 = 判齐成品；**摘出先于调用**保护执行
        //   中闭包，二次进来摘空即静默（晚到的交付/取消打空槽——误恢复结构性不可能）。
        //   onPostStop 不在此（撤除归调用侧：正常路 dispatch_ 自投顺手撤、取消路放锁钩子）。
        void operator()(const QByteArray frame)
        {
            if (const auto f = std::exchange(resume_, nullptr))
            {
                result = frame; // 先落成果再恢复（await_resume 在 resume 后读）
                f();
            }
        }
    };

    // ── 带锁校验口（三十八裁后仅剩 start 一口——原对称的 finishRun(lock)/finishRun() 双口
    //    随"取消 = 析构"整族退役：收 run 不再是设备动作，等待器亡 → rs 亡 → 弱桩过期即收。
    //    锁谓词在 DeviceBase protected，本层血脉直用 [三十四裁]。）──

    // [主] 下发运行并**出借 run 本体**（三十八裁弱持形：设备造 rs、上弱桩、返强份额——
    //   强引用唯一住等待器 [归属定型补完到 run 本体]；续体槽 resume_ 由等待器随后装填，
    //   同主线程序列化担保队列交付不早于挂起完成）。严格口径 canEngage（lockMatches +
    //   onPreLock [下级就绪]；lock 为空即裸路径）。次序即语义：**先 onPreStart（外围就位
    //   ——上半在此发启动命令 + 起表，败即不上桩）、后上桩出借**——钩子窗口包住 run 窗口，
    //   且上桩依赖 onPreStart 成功（"代码检查变执行依赖"判例照旧）。返回空 = 拒收
    //   （参数空 / 被占 / 未连 / 命令没发出去）。**meta 原物透传**（代客解引用铁律）。
    [[nodiscard]] std::shared_ptr<RunState> start(std::shared_ptr<const MetaT> meta, const std::shared_ptr<DeviceLock> &lock)
    {
        if (!meta)
        {
            statusBar_.showMessage("运行参数为空，无法启动");
            return nullptr;
        }
        if (!canEngage(lock))
            return nullptr;
        if (!onPreStart(meta)) // 上桩**之前**：外围先就位；备不起来（≈设备没连接）就不上桩
            return nullptr;
        auto rs = std::make_shared<RunState>(std::move(meta));
        run_.store(rs); // 弱桩观测（shared→weak 隐转）——本桩只看不管命
        return rs;      // 强份额出借：寿命自此归等待器（run 寿命 = 挂起期）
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
    //     它只从 start / 重发调用，**永远够不到析构期**，故可以强制；
    //   · onPostStop **非纯虚、默认空体**——历史上 ~DeviceCore 兜底会经 finishRun 调到本口，那时上半
    //     与官邸都已半毁，纯虚在此 = **purecall 崩溃**（与原 buildStopCommand"在此会退化到
    //     默认空"同一判例）。
    //   形制不齐恰是语义诚实：**能否强制由调用点定，不由整齐定**（同 Handle 四原语判例）。
    //
    // **消费者 = 上半 Device**（本层**不硬编码**启动/停机命令："我们不打算在 DeviceBase 层
    //   提供 onStart 和 onStop 的直接实现，这是一种硬编码"[用户]）：它用这两口发启动/停机
    //   命令 + 起停看门狗，数据从形参 meta 里取。
    // **onPreStart 返回"备好了没"**（用户裁）：上半在此发启动命令——**发不出去基本就是设备
    //   没连接**，返 false 即 start 不上桩。这把"设备是否打开"从**代码检查**变成了**执行
    //   依赖**（原先那道 handle_.isOpen() 遂删——它问的那个问题，发送本身会答）。
    //   也给"onPreStart 必须先于上架"补了个硬理由：**上架依赖它成功**，不再只是对称。
    //
    // **形参收 `std::shared_ptr<const MetaT>`**（2026-07-18 全栈裁"调用点不替下游解引用"翻案
    //   2026-07-17 的 `const MetaT&`）：start / 交付点 / 看门狗三处调用点不再 `*meta` 替本口
    //   解引用，传 meta 原物下来。**onPreStart 亦不解引用**——把 meta 原物再透传给 build 二口
    //   （buildStartCommands / expectedDurationMs 亦已收窄成 shared_ptr [全栈裁补]，真用 meta 字段的
    //   自解 `meta->`）。判空**不跟着挪**：meta 由 start 门卫 / RunState 构造期不变量担保非空，
    //   本口零判空（给必非空的东西加判空 = 把 bug 藏进 else 支 [十二裁修正案 ③]）。onPostStop 压根
    //   不看 meta（形参纯形制）。
    [[nodiscard]] virtual bool onPreStart(std::shared_ptr<const MetaT> meta) = 0;
    virtual void onPostStop(std::shared_ptr<const MetaT> /*meta*/) {}

    // ══ run 观测面（三十八裁弱持形——RunState 本体已迁 public [等待器要具名其型 + start
    // 返回类型要在声明处看见它]；本域只剩上半真正要裸读的弱桩 run_）══

    // [跨线程：原子] run **弱桩**（三十八裁弱持翻案 [用户："rs_ = std::atomic<std::weak_ptr<
    // RunState>>，放弃强引用……上层欲要停止设备，不用再跑去调用设备指令了，可以直接清除
    // 状态"]）：强引用唯一住等待器 [寿命 = 挂起期]，本桩只观测——promote 得活 = 收集中，
    // 空/过期 = idle。**取消 = 析构**：等待器亡 → rs 亡 → 本桩自动过期 → worker 下一包
    // promote 失败即 idle，设备零参与。写方仅二：start [主] 上桩、dispatch_ 判齐后 [worker]
    // 清桩（摘桩止喂——晚清无害，交付 one-shot 在 rs 值槽仲裁；两写方序列因果不交叠：worker
    // 清桩先于其投递、主线程新 start 后于该投递的交付）。看门狗 [主] 只 promote 读。
    // 原三写方 CAS 编舞（判齐 CAS / 取消 exchange / 看门狗顶替）整体退役。
    // **protected 裸读**（"读取敏感操作裸读取，有风险能直接看出来"[用户裁]——皮不该盖风险）：
    // 消费者 = 上半 Device::onWatchdogTimeout（promote 要 meta + 判 run 还在不在 + 置重启位）。
    // MSVC atomic<weak_ptr> 自旋锁实现，每包一次 load + promote，纳秒级。
    std::atomic<std::weak_ptr<RunState>> run_;

private:
    // 层级不变量的落地（DeviceBase 私有虚——覆写私有虚合法，锁骨架经此够到模板层）：
    // 加锁的前提是 Handle 已激活。对仗下方 onPreStart（run 的前置钩子）。
    [[nodiscard]] bool onPreLock() const noexcept override { return handle_.isOpen(); }

    // （原 `void stop() noexcept override { finishRun(); }` 已随 DeviceBase 的公开纯虚 stop
    //   一并删除——它存在的唯一理由是给协程一个多态入口，而协程如今握的是闭包。见 DeviceBase 类注。）

    // ══ run 状态机私有域（三十八裁弱持翻案后**清空**）══
    // （原 startRun [门卫 + onPreStart + 原子上架] 已并入公开 start [造 rs 上弱桩出借强份额]；
    //   原 finishRun 取消口 + "仲裁与递交分家"的 CAS-in-worker 长卷 [判齐 CAS / 取消 exchange /
    //   看门狗顶替，三写方一把自旋锁] 整体退役——**取消 = 析构**后设备端无收 run 动作，one-shot
    //   仲裁塌缩为 rs 续体值槽的一次普通 exchange [仅主]；"先 exit 后 Decode"次序由 dispatch_
    //   摘桩→投弱保持。全史见档案十六裁/三十八裁。）

    // ══ 协议决策层（RX 一口，私有纯虚——官邸的判齐实现面：懂协议、收集/判齐。**TX 那口没了**
    //    ——见上方 send 注：Device 层没有应用层信封可加，onTX/TXRuling 删）══
    //
    // [worker] **RX 判齐口——返回成品帧（QByteArray 裸值 [三十五裁]）**（2026-07-17 用户裁："把 Device 层的 RX 和 TXRuling
    //   删了，**实际上 bool 就能表达 collector 语义**"）。Device 层的裁决其实只有一问一答：**齐了没**。
    //   Handle 层那套 RXRuling（Decode/Reject/Drop + exit）在这层是牛刀——三官邸从没用过 Reject/
    //   exit，Decode 又永远绑定"收 run"（judge 完这次 run 就该结束——见 dispatch_ 注的"先 exit
    //   后 Decode"）。"有 Decode 但不 exit"（判齐一帧却继续跑）那个唯一用例是连续采集测试，如今
    //   测试走协程 `while` 循环、每帧各是一次 run，遂不需要。于是裁决塌缩成一个"齐/未齐"信号。
    //   · **返回值即那个 bool，且顺手把成品捎出来**：**空帧 = 未齐**（继续收）；**非空 = 齐**，
    //     返回的就是成品帧。空判恒 isEmpty（不玩 isNull/isEmpty 之辨——null/empty 之分在 Qt
    //     各操作间不保序，而判齐成品必有料，空即未齐足矣）。**为何返成品帧而非光 bool**：当年是防看门狗 store(nullptr) 恰在
    //     判齐边界把斗清了、dispatch 二次读斗误报失败（真窗口）；十六裁后看门狗不碰斗（重发 =
    //     换 rs 载体），那个窗口的对手消失——但**成品当场攥在手里、不经中转**依旧是更直的通路，
    //     形制不回退。
    // **形参收整个 rs**（用户裁："onRX 直接传 rs，它要访问数据"）：判齐参照 `rs->meta` + 料斗
    //   `rs->collector`（跨包累积的官邸用，如 Hfnl；一次成形的官邸不碰它，如 Sqaf）都在其身。
    //   **收 `shared_ptr<RunState>` 而非 `RunState&`**（2026-07-18 全栈裁"调用点不替下游解引用"翻案此前的
    //   `RunState&`）：dispatch_ 不再 `*rs` 替官邸解引用，传 rs 原物；官邸解自己的 `rs->`、**不重复
    //   判空**——rs 由 dispatch_ 的 idle 门 + RunState 构造期不变量担保非空（挪的是解引用不是判空）。
    [[nodiscard]] virtual QByteArray onRX(const QByteArray &raw, std::shared_ptr<RunState> rs) = 0;

    // （原 [主] 数据链路钩子 consumeData 已删——"consume 其实没那么必要，其实可以由 onRX
    //   来完成，子类判断数据已经收集完成，自己就已经可以着手 consume 了"[用户]：判齐当场
    //   官邸手里既有帧也有 meta，无须再让机制层跳回主线程转交一次。前提"每次都要传 meta 到
    //   onRX"本就不是代价——dispatch_ 每包必读 run_ 判有无 run 在飞，顺手就传。）
    // （原 [worker] 私有虚 onInit 已删——2026-07-17 用户裁："onInit 删，`if (rs->needInit.
    //   exchange(false))` 这个检查**让具体子类去做，我们无需操心**"。收集器住进 RunState 之后，
    //   "该重来了"就是"料斗是空的"，官邸自己 load 一眼即知，不需要基类替它 exchange、更不需要
    //   一个专门的虚口来通知它。**一件事一处表达。**）

    // [主] 正常断开级联槽（接线在本层 ctor）：**只剩扔锁一步**（三十八裁——原①"收 run =
    //   finishRun()"随"取消 = 析构"退役：扔锁经取消桥收掉协程当前的等待 → 等待器亡 → rs 亡
    //   → 弱桩过期，run 自然收，**哪怕那 run 在别的设备上**［取消桥，见 DeviceLock 注］；
    //   外围撤除 [停表/停机命令] 由 releaseLock 的 onLockReleased 钩子顺手办）。幂等；
    //   connected==true 不动作（Device 不自启 run）。仅主动断开/析构触发（见 ctor connect 注）。
    void onConnectionChanged(bool connected)
    {
        if (!connected)
            this->releaseLock();
    }

    // [worker] 裁决派发**闭包本体**（对仗 Handle::dispatch_——每层的字节入口都是成员闭包，
    //   注入下层当其 onData：本闭包即 handle_ 的 onData [ctor 注入]，Handle 的 Decode 产物
    //   直落于此）。三十八裁弱持形四拍：
    //   ① **promote 弱桩**（空/过期 = idle 丢——"取消 = 析构"的观测面：等待器亡桩自动过期，
    //     设备零参与。判 rs = 问"有无任务在飞"、非防错 [2026-07-18 用户裁]；promote 的局部
    //     强份额保活到本包处理完——"rs 短暂活过等待器"仅限本 feeding 期 [用户：允许]）；
    //   ② **重启位判清斗**（看门狗新斗信号 [将就案]——置位则 `collector = {}` 从头收，RunT
    //     默认构造即空斗契约；基类代清，官邸零触达）；
    //   ③ 喂 onRX 判齐：**空帧 = 未齐**继续收；**非空 = 齐**——**先摘桩（止喂）后投递**
    //     （"先 exit 后 Decode"次序保持 [用户]；摘桩晚清无害——one-shot 仲裁在 rs 值槽）；
    //   ④ **投弱不投强**（用户裁："不传递 shared_ptr 给 invokeMethod，传 weak_ptr，让
    //     invokeMethod 自己在主线程中去锁句柄和 deliver"——递交不给 rs 续命）：主线程
    //     promote-or-silence → onPostStop（外围撤除先于恢复 [窗口语义]）→ (*rs)(frame)
    //     （交付即恢复——取消与交付同门仲裁于 rs 值槽 exchange [仅主]）。
    //   **声明必须先于 handle_**（成员按声明序初始化，ctor 把本闭包转交 Handle 当 onData）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        const std::shared_ptr<RunState> rs = run_.load().lock(); // ① promote 观测：空/过期 = idle 丢
        if (!rs)
            return;
        if (rs->restart.exchange(false)) // ② 看门狗重启位：新斗从头收
            rs->collector = {};
        const QByteArray frame = onRX(raw, rs); // ③ rs 原物交下去（调用点零解引用）；空=未齐 / 非空=齐
        if (frame.isEmpty())
            return; // 未齐：继续收
        run_.store({}); // 摘桩止喂（先于投递——"先 exit 后 Decode"）
        QMetaObject::invokeMethod(
            this, [this, w = std::weak_ptr<RunState>(rs), frame] // ④ 投弱：等待器亡则主线程 promote 必败静默
            {
                if (const auto live = w.lock())
                {
                    onPostStop(live->meta); // 外围撤除先于恢复（停表 + 停机命令）
                    (*live)(frame);         // 交付即恢复（one-shot 在 rs 续体值槽）
                }
            },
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
//   onPreStart(meta)  —— run 即将开始：发 buildStartCommands + 起表；返 false 即下半不上桩
//   onPostStop(meta)  —— run 已经结束：停表 + 发 buildStopCommand（正常判齐路由 dispatch_
//                        交付前调；取消/断联/收尾路经 onLockReleased 钩子转发——三十八裁将就案）
//   onWatchdogTimeout —— 到点 = **重发**，不是失败（置 rs 重启位、同 meta 重发——三十八裁
//                        不换载体；十六裁换载体戏法退役）
// **表的起停全在两口 + 放锁钩子里**：正常/取消/断联/析构任一路径都必过其一停表，迟到 fire
// 结构不可能。与下半 DeviceCore 更像一个类（垂直分工小分层）。
// （用户已记方向：看门狗与 onPreStart/onPostStop 迁等待器——本形是迁移前的将就。）
// ============================================================
template <typename HandleT, typename MetaT, typename RunT = QByteArray>
class Device : public DeviceCore<HandleT, MetaT, RunT>
{
public:
    using Core = DeviceCore<HandleT, MetaT, RunT>;
    using ParamType = typename Core::ParamType;
    using MetaType = MetaT;

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Core(statusBar, parent)
    {
        watchdog_.setSingleShot(true);
        // PMF + receiver=this（自操作槽纪律）：this 亡连接亡。
        // （断开级联的接线已上移 DeviceCore——它只要无验证 releaseLock，那一层够得到。）
        QObject::connect(&watchdog_, &QTimer::timeout, this, &Device::onWatchdogTimeout);
    }

    // （~Device 已消亡：扔锁归 ~DeviceBase［锁是它的成员，析构期安全——用户裁］；原"收 run
    //   归 ~DeviceCore"亦随三十八裁退役——run 归等待器所有，设备无账可兜。）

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

    // [主] **外围撤除**：停表 + 发停机命令（正常路 dispatch_ 在交付前调——撤在 resume 之前；
    //   取消/断联/收尾路经下方 onLockReleased 转发进来）。两件皆不吃 meta（形参纯形制）。
    void onPostStop(std::shared_ptr<const MetaT> /*meta*/) override
    {
        watchdog_.stop();
        this->send(buildStopCommand());
    }

    // [主] 放锁外围撤除钩子（三十八裁将就案——见 DeviceBase 声明注）：转发 onPostStop（两件
    //   皆 meta 无关，交空即可）。取消路零延迟：final_suspend 放锁当场停表 + 发停机命令；
    //   重复撤幂等无害（正常完成路 onPostStop 已在交付时发过，本口锁段末再发一次——停表
    //   no-op、Hfnl 空停机表零发送、Sqaf 对已停云台重发停无害）。
    void onLockReleased() noexcept override { onPostStop({}); }

    // [主] 看门狗到点 = **失败重发**（用户裁："onWatchdogTimeout 当然是失败重发了"——不是
    //   超时失败。重试权仍在设备层：同一个 meta 继续跑）。
    //   **三十八裁弱持形：载体不换，置重启位**（"看门狗暂时加重启位"[用户裁三选一取此]——
    //   原十六裁"换新 RunState 顶替得新空斗"的戏法随设备弃强引用退役 [rs 归等待器，设备换
    //   不动]）：promote 弱桩取 rs，置 restart 位（worker 下一包见位清斗 = "新斗从头收"，
    //   脏半截不入判齐），同 meta 重发 + 重新起表。promote 失败 = run 已亡/已收 → 静默不发
    //   ——**僵尸重发结构性消亡**（原"僵尸 run 看门狗重发至下次 start 顶替"的语义账随弱桩
    //   一并销）。（原 onDone 弱份额拷贝/CAS 顶替/复活僵尸辩护整段退役——载体唯一无换手。）
    //   **裸读而非包一层**（"读取敏感操作裸读取，有风险能直接看出来"[用户裁]）。
    //   （挂账 [十六裁发现] 照旧：onPreStart 发失败短路在起表之前，瞬时发失败即重试链断
    //   [真断连由 connectionChanged 级联兜底]，要不要"失败也起表"待裁。）
    void onWatchdogTimeout()
    {
        const auto rs = this->run_.load().lock(); // promote 观测（弱桩）
        if (!rs)
            return; // run 已亡/已收——本次到点静默作废
        rs->restart.store(true); // 新斗信号：worker 下一包先清斗再收
        onPreStart(rs->meta);    // 同一 meta 原件重发 + 重新起表（载体不换；零代解）
    }

    // [仅主] 重发看门狗：单发；onPreStart 起表（表长 = expectedDurationMs）、onPostStop 停表
    // ——**表的起停全在两口 + 放锁钩子里**（三十八裁），任一收尾路径必过其一。
    QTimer watchdog_;
};

// 具体设备（SerialDevice / PcapDevice）连同各自的 Session / Handle
// 定义在各自的 <XxxDevice.h> 里——Session 形态不对齐，经 Device 二次封装才对齐。

// （原独立 RAII 模板 Locker 已随三十裁消亡——"返取消句柄→返锁→返 bool"三连语义收紧：加锁/
//   释放整体收进协程 promise，锁本体不出借，SelfLock 一并亡。三十一裁 Locker 曾以 **promise
//   私人幕僚**形态复活于 DeviceCoro.h，三十六裁再度解散 [用户："DeviceLock 去皮后 Locker 是
//   不是也没那么必要了"]——锁务（名单 + acquire/release 二口）收归 promise 本体：TryLock 递
//   名单 → p.acquire 逐台试锁；释放 = final_suspend 早放（防 done 帧滞留期占设备）+ 令牌
//   寿命兜底（令牌即 cancel_ [三十三裁]，帧亡 weak 过期、lockMatches 当空闲）。）
