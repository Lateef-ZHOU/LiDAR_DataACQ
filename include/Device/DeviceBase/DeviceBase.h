#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <QByteArray>
#include <QList>
#include <QUrl>
#include <QMetaObject>
#include <QObject>
#include <QString>
#include <QTimer>
#include "Device/DeviceBase/DeviceLog.h"  // 本台日志（全局状态栏退役后的消息出口）
#include "Device/DeviceBase/HandleBase.h" // Handle<> / DataCallback / HandleLike
#include "Device/DeviceBase/RunBase.h"    // 运行词汇底座：DoneFn / DeviceLock / Collector / CollectorLike

class QQuickItem; // 同理：机制层不为 QML 面拖进 QtQuick 头

// 锁令牌 DeviceLock（小类住 RunBase.h：持等待器现造的取消 lambda，ring() = 打断当前挂起的等待）：
// 每帧至多一把，名下多台设备 weak 观测同一把；强份额唯一住 promise::lock_（空 = 未持锁）。
// 放锁 = **令牌临死前逐枚促调归还回执**（2026-09-21，见 DeviceLock::enroll）——各设备就地清槽 +
// 喊一声，于是"放锁"对界面是个事件。设备主动扔锁（断联级联 / 析构兜底）经 releaseLock /
// dropLock promote 促调令牌，收协程当前的等待。
//
// **锁的存活已不再与协程的存活挂钩**（2026-09-21 用户更正，前一版注把它说成"承重"是错的）：
// 弱观测当初承的那份重是"设备能知道协程还在不在"——那个上层用户**已经没有了**：打断走铃
// （铃只弱观测等待器的 Cell，不碰协程帧）、放锁走回执，两条都不问协程死活。设备这一头持 weak
// 今天只剩两个纯机械用处：**owner 比身份** 与 **promote 摇铃**。
// **保证放锁的是 `~DeviceCoro` 那两拍**（先 ring 让协程体面收尾、再 destroy，而 destroy 连
// promise 的令牌一并带走 ⇒ 回执必开火），**不是 weak 的过期**。`lockMatches` 里 expired 那一支
// 今日无可达客户，留着是零成本的保险，不是在用的语义（判据见该处注）。

// DeviceBase — 设备非模板基类：锁层骨架 + identity 鉴权。
// 模板无关的锁职责收在这；"下级是否就绪"以私有虚 isOpen 下放模板层。
// 承载 QObject（invokeMethod / connect 靠它）；有一个自有信号 statusChanged，故带 Q_OBJECT。
// 鉴权口径：lockMatches(p) = 空闲 OR 锁匹配，叠加 isOpen = canEngage——
// 空闲时任何锁（含 null）都过；被 A 占用时 B（或 null）过不了，跨模块 kill 天然失效。
//
// **状态对界面只有一个出口**（2026-09-21 用户定案）：`statusChanged(QString)`，载荷就是那行字。
// 从前界面各接各的底层事件（连接态接 connectionChanged、占用态没有事件只好点击时现问），
// 于是"云台已连上但那一栏还写着未连接"这类 bug 成批出现。如今四个触发点全归一口：
//   连上 → 「空闲」 · 加锁 → 占用者名 · 放锁 → 「空闲」 · 断开（先收拾 run 与锁）→ 「未连接」。
// 界面只接这一口；要更细的结构（状态点的颜色）就**现问** isOpen / isLocked——事件只决定何时问。
class DeviceBase : public QObject
{
    Q_OBJECT
public:
    explicit DeviceBase(QObject *parent = nullptr) : QObject(parent) {}

    // 本台设备的日志 [任意线程写、主线程读]。**设备知识**：连接过程、发送失败等消息记在自己名下，
    // 设备页的日志栏直接接它（2026-09-14 用户裁定：全局 AppStatusBar 退役，每台设备各一份）。
    [[nodiscard]] const DeviceLog &log() const noexcept { return log_; }

    // 下级就绪谓词，模板层实现（→ handle_.isOpen）。层级不变量：上级加锁的前提是下级已激活。
    // **公开**（2026-09-14）：设备页据此显示连接状态——按"纯转发皮不留，虚函数直接公开"，不另包一层。
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;

    // ── 设备页（2026-09-14 立、2026-09-21 全面 QML 化）────────────────────────────────
    // 设备页只认这三口加上 log() / isOpen()。三口**纯虚**：每台设备都得说清自己在界面上长什么样。
    //   · sectionUrls —— 右栏分区交**身份**：每块一个 .qml 的 URL。**族层定套数、官邸填内容**
    //     （云台：连接 / 状态与定位 / 控制；采集卡：连接 / 控制），标题长在那份 QML 自己身上。
    //   · chartsQml   —— 绘图区怎么摆，同样是一个 .qml 的 URL：**一张就铺满、多张进标签页**
    //     这件事归官邸自己说（它才知道有几张、各叫什么名）。
    //   · chartItems  —— 图表**借出清单**，只管寿命不管摆放：设备页把它们挂进 QML 场景时只是
    //     换了 parent，析构前必须摘还，否则 QML 的父子链会把设备的成员删掉。
    // 分区与图表里的按钮接本设备的槽、输入值由设备自持的参数对象保管——那些零件只有一份，
    // 故**每台设备只做一次**，QML 那边反复加载卸载都不影响。
    // 日志不在其列：它就是本层的 log()，设备页自己摆。
    [[nodiscard]] virtual QList<QUrl> sectionUrls() = 0;
    [[nodiscard]] virtual QUrl chartsQml() = 0;
    [[nodiscard]] virtual QList<QQuickItem *> chartItems() = 0;

signals:
    // [主] **本台状态变了**（2026-09-21 用户定案，取代原先的 connectionChanged）。
    // 载荷就是给界面看的那行字（见 status()）——界面直接显示，不必自己拼、更不必自己维护一份状态。
    // 四个触发点：连上（「空闲」）、加锁（占用者名）、放锁（「空闲」）、断开（「未连接」，
    // 且**先**收拾好 run 与锁再喊）。连接态语义随 Handle：瞬时掉线静默重连不喊。
    void statusChanged(const QString &status);

public:
    // [主] 现在这行字。信号载荷与它同源，故"推来的"与"现问的"永远是同一句话。
    // 占用优先于连接：被占着时先说谁占着（占用的前提本就是已连接）。
    [[nodiscard]] QString status() const
    {
        if (isLocked())
            return QStringLiteral("被「%1」占用").arg(holder_);
        return isOpen() ? QStringLiteral("空闲") : QStringLiteral("未连接");
    }

    // 锁兜底。此时协程必已先亡（任务对象与设备页先于设备析构）→ promote 空 → 静默（促调链上现挂着
    // stop 虚口，本不变量遂比先前吃紧——stop 因此非纯虚，半毁对象上退化空体而非 purecall）。
    // **同一条不变量也担保了回执那头**：令牌里挂着的归还回执捕的是 this，协程先亡 ⇒ 回执已随令牌消失。
    // **走 dropLock 而不是 releaseLock：半毁对象上不许喊**——status() 要问 isOpen，而那是纯虚，
    // 动态类型此刻已退回本层，喊一声就是 purecall（同 stop 非纯虚那条判例）。
    ~DeviceBase() override { dropLock(); }

    // 加锁：canEngage 通过则持有。按值收弱 + move 入槽，全程不保活。
    // holder = 占用者名字（经 TryLock 透传，只作显示）。
    // **空令牌是空动作**（返 true、不落槽、不喊话——见定义处），故本口幂等；
    // 返 false 只有一个意思：**此刻这台设备用不了**（别人占着 / 没连接）。
    [[nodiscard]] bool tryLock(std::weak_ptr<const DeviceLock> lock, QString holder);

    // ── 锁的只读面（2026-09-14 用户裁定）：给界面显示"占没占、谁占着"。[主]
    // **只作显示，裁判仍是 tryLock**：界面收到 statusChanged 时现问一遍，点开始那一刻才真正抢锁。
    // （2026-09-21：放锁如今**是**事件了——协程收尾时经令牌的归还回执主动放，见 tryLock 与
    // DeviceLock::enroll。本口遂不再是"唯一能知道占用态的办法"，只是那一问的答案。）
    [[nodiscard]] bool isLocked() const noexcept { return !lock_.expired(); }
    // 占用者名字：试锁时经 TryLock 透传（设备页的控制协程交"设备控制"，任务交任务名）。空闲时交空串
    // ——名字与锁同进同出：tryLock 写、dropLock 清；本口读前先判锁在不在（同上，保险而非在用语义）。
    [[nodiscard]] QString holder() const { return isLocked() ? holder_ : QString(); }

    // [主] 停止 = 打断口（验锁进门，交空斗促发 = 没成）——**签名不依赖 CollectorT，故可在锁层
    // 立虚**：撤单方（等待器）遂能只认 DeviceBase & 收尾，零类型擦除。start 吃 CollectorT 做不到，
    // 两口形制不齐恰是语义诚实（同 Handle 四原语判例：能否具名由语义定，不由整齐定）。
    // start 侧的对称手段曾是构造期模板擦除（RunItem / StartFn，两者均已退役；见本文件尾）——
    // 那条路的现状是：等待器按族模板化，start 由族口 begin 静态转发。（旧注留形如下：模板 ctor 把 (DeviceT &,
    // CollectorT) 收进无名闭包，出口只剩 DeviceBase *）。两种擦除手段不同源是语义使然：虚口是**设备
    // 自己的能力**（谁都能停我），闭包擦除是**下单件的建造术**（把型号收进一次性的启动闭包）。
    // **非纯虚**（默认空体 = 锁层本无 run 可停）：~DeviceBase 的 dropLock 促令牌，促调链上
    // 挂着本口，纯虚打在半毁对象上即 purecall 硬崩——判例"析构兜底路径上的虚函数不得纯虚"
    // （同 runChanged 当年定案）。代价 = 派生漏覆写即静默不停机，但硬崩更不可接受。
    virtual void stop(const std::weak_ptr<const DeviceLock> &) {}

protected:
    // [主] 归还锁 + **喊一声**：**验锁进门**（lockMatches：空闲，或出示的正是持有者的令牌），
    // 槽本来就空则是空动作、不喊（与 tryLock 的空判对称：重复释放不重复喊）。
    // 协程收尾的归还回执促的就是它，回执把自己那枚令牌原样出示回来——**期间已易主由
    // lockMatches 当场挡下**（槽里换成了别人的活令牌，owner 不等），回执遂不必自带核对。
    // 断开级联与析构兜底都**不走本口**：它们要无条件收锁、且要喊的不是「空闲」
    // （见 Device::onConnectionChanged 与 ~DeviceBase），走静默的 dropLock。
    void releaseLock(const std::weak_ptr<const DeviceLock> &lock);

    // [主] 摘锁 + 摇铃，**不喊**。releaseLock 的身子，另两个调用者要自己决定喊什么 / 喊不喊。
    void dropLock() noexcept;

    // 锁谓词：空闲（槽空，或 expired）或 owner 恒等。
    // **expired 那一支今日无可达客户**（2026-09-21）：令牌一死回执必跑、槽是被**显式**清掉的，
    // 读到"槽里放着一枚死令牌"那一瞬只存在于回执逐枚开火的间隙，而那期间没有第二个读者。
    // 留着是零成本的保险（weak 本就这么比），别把它当成在用的语义——真正保证放锁的是 ~DeviceCoro。
    // C++20 无 owner_equal，双 owner_before 否定即标准拼写；空 weak 无控制块：
    // 空闲槽对任何来者恒过（expired 短路），活槽对空来者恒拒（owner 必不等）。
    [[nodiscard]] bool lockMatches(const std::weak_ptr<const DeviceLock> &p) const noexcept
    {
        return lock_.expired() || (!lock_.owner_before(p) && !p.owner_before(lock_));
    }
    // 严格谓词：锁验证 + 下级就绪。tryLock 与 Device::start 用。
    [[nodiscard]] bool canEngage(const std::weak_ptr<const DeviceLock> &p) const noexcept
    {
        return lockMatches(p) && isOpen();
    }

private:
    // 槽里**有没有东西**——注意问的不是死活。
    // **不能用 isLocked() 代替**：归还回执被促调那一拍令牌正在死，槽里明明还放着那枚令牌，
    // 而 `expired()` 已为真；拿 isLocked() 判会把**唯一一次真放锁**当成空动作、一声不吭。
    // 空 weak 无控制块，与另一个空 weak owner 恒等——这就是判据。
    [[nodiscard]] bool lockSlotEmpty() const noexcept
    {
        const std::weak_ptr<const DeviceLock> none;
        return !lock_.owner_before(none) && !none.owner_before(lock_);
    }

    DeviceLog log_; // 本台日志（值持有；派生层与 Handle 经 log() 取 const 引用，post 是 const）

    // 弱锁（identity 鉴权；绝不对外泄露）。**const 指向物是设计**：本层只需比对身份与摇铃，
    // 换弹权归协程（唯一持非 const 份额者），故这里 promote 出来也换不了弹——见 DeviceLock 类注。
    std::weak_ptr<const DeviceLock> lock_;

    // 占用者名字（与 lock_ 同进同出：tryLock 写、dropLock 清；**只经 holder() / status() 读**）。
    // 住设备的锁槽旁而不住令牌里：令牌出生于协程 promise，试锁钩子只拿到它的 const 弱形（换弹权由 const
    // 把守）——往令牌里写名字就得给 TryLock 开写权限。写在这里效果相同，锁机制一字不动。
    QString holder_;
};

inline bool DeviceBase::tryLock(std::weak_ptr<const DeviceLock> lock, QString holder)
{
    if (!canEngage(lock))
        return false; // 别人占着 / 没连接：这台设备此刻用不了
    // ── **空令牌 = 没加锁：空动作，返 true、不落槽、不喊话**（2026-09-21 用户定案）──────────
    // 空 `{}` 是"我不持锁"的口径（`send` / `setMounting` 那几口用它：空闲就放行），
    // **不是一个能持有的身份**。加一把空锁什么也没发生，那就该什么也不说。
    // **为什么返 true 而不是 false**：本口问的是**此刻这台设备能不能给我用**，而空令牌在空闲
    // 设备上当然能用（`canEngage` 刚点过头）；返 false 会让调用方误以为被谁占了。返 true 则
    // 本口是**幂等**的——加空锁 / 放空锁都是可重复的空动作。代价明码：`返 true ⟺ isLocked()`
    // 这条对等关系只在令牌非空时成立，换来的是幂等性，用户裁定后者更值钱。
    // **空判必须排在 canEngage 之后**：别人占着 / 没连接时仍要如实返 false（那是真的用不了），
    // 而不是被"反正你也没锁"一句糊弄过去。
    const auto token = lock.lock();
    if (!token)
        return true;
    // **挂一枚归还回执**：令牌一死（协程 co_return 的 final_suspend / 帧亡）就促调它，
    // 于是"放锁"从一次悄无声息的弱指针过期变成一个**事件**——界面不必再靠点击时现问。
    // 回执把自己这枚令牌原样出示回来，核对由 releaseLock 的 lockMatches 统一做——
    // "期间已被别人锁上"时槽里是别人的**活**令牌，owner 不等，当场挡下。
    token->enroll([this, lock] { releaseLock(lock); });
    lock_ = std::move(lock);
    holder_ = std::move(holder);
    emit statusChanged(status()); // 占用者名字（status 读的就是刚写下的 holder_）
    return true;
}

inline void DeviceBase::releaseLock(const std::weak_ptr<const DeviceLock> &lock)
{
    if (!lockMatches(lock))
        return; // 不是持有者出示的令牌：不动别人的锁（"期间已易主"在此当场挡下）
    // **放一把本来就不存在的锁 = 空动作，不喊**（与 tryLock 的空判对称）：喊话是"锁态变了"的
    // 通知，不是"有人调过放锁"的回音。**出示空令牌恒落入本支**——空令牌只在空闲设备上过得了
    // lockMatches，而空闲设备的槽本就是空的，故"放一把空锁"与"重复释放"是同一件事，同一条路。
    if (lockSlotEmpty())
        return;
    dropLock();
    emit statusChanged(status()); // 放了 → 「空闲」（断开那一路不走本口，见 Device::onConnectionChanged）
}

inline void DeviceBase::dropLock() noexcept
{
    const auto lock = std::exchange(lock_, {}); // 摘出即防重入
    holder_.clear();                            // 名字与锁同进同出
    if (const auto fn = lock.lock())
        fn->ring(); // 摇令牌即取消：收协程当前的等待；令牌已亡则静默（归还回执促调时正是此情形）
}

// ============================================================
// Device<HandleT, CollectorT> — 设备模板层（双钉扣模板口 HandleLike + CollectorLike）：锁骨架
// 之上住着**一次 run 的全部状态**（看门狗回迁——可靠性是设备内政，不出协程）：
//   · run_ **单槽**：`atomic<shared_ptr<const State>>`——State 是**私有嵌套聚合**（斗 + 完成
//     回调两员一体，**本层之外无人认识它**），**在岗 ⟺ run 进行中**（闲忙谓词即它）。主线程
//     装（start）/ 换（restart CAS）/ 清（teardown exchange），worker 只 load 与**判齐 CAS
//     摘走**。摘走 = 注销 = 独占交付权，一个动作办三件事，无独立注销仪式、无两份账。
//   · watchdog_ [主]：到点 = 本次尝试作废，造新斗 + CAS 换状态 + 重发 + 再起表（restart）。
// 型号知识全在具体 Collector（命令 / 时限 / 判齐 / 攒料 / 造下一只，见 RunBase.h）——设备零型号
// 知识；**成品形制亦然**：交付递的是斗份额本身，成品什么形制、怎么取，归具体收集器自定读口与
// 使用端，机制层不认识任何成品类型。
//
// 线程纪律：[主] 仅主线程；[worker] 仅 worker 线程（pcap_loop / 阻塞 read，无事件循环）。
// 状态的交接：**指向物不可变、整块换指针**（State 那份 const）；斗的收集区判齐前 worker 独
// 写，判齐即 CAS 摘状态——worker 此后不触斗，判齐前的写经 invokeMethod 队列 happens-before 移交
// 主线程只读，斗上全程单写者。斗的**指示区是 const**，主线程 makeSelf 与 worker 进料遂可并发。
// 表（QTimer）是 [主] 资产：worker 判齐后必须投递回主线程停表 + 促发，这一跳无法省。
// ============================================================
// **本层的基类写死 DeviceBase，不可配置**（2026-09-06 定案）：设备族不从这条链上插进来，
// 而是**旁挂**——族基（GMBDeviceBase / DAQDeviceBase）是不继承任何东西的纯接口，由族模板层
// 多重继承 `Device<H,C>` + 族接口，再以一口 `device()` 交出自己的 DeviceBase 面。
// 那样机制层一个字不动，"地基"不是模板参数、读代码时一眼可见。
// （曾短暂做成 `Device<H,C,BaseT=DeviceBase>` 把族基串进链里，单链、族基指针免费上行、族基还
// 能带 Q_OBJECT。用户裁定不走那条：机制层的基类可配置这件事本身不可接受，且那套形制在本仓库
// 无先例、扩展性未知。代价记在 GMBDevice.h 头注。）
template <HandleLike HandleT, CollectorLike CollectorT>
class Device : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using CollectorType = CollectorT; // 本层的收集器型，供族层与官邸回指
    using FeedType = typename CollectorT::Feed; // 喂斗的那一口是什么（2026-09-16：采集卡族字节、云台族位形）

    // **本层持具体收集器型而非基类 Collector**：`makeSelf` 要返自身具体型，而协变返回不适用于
    // 值类型，故它进不了契约基类、只能 duck-typed——拿着具体型才调得动（见 RunBase.h::Collector
    // 类注）。另外四口已是真虚口，持具体型于是顺带把它们连同 feed 一并靠 final 去虚化直调。

    explicit Device(QObject *parent = nullptr)
        : DeviceBase(parent), handle_(this->log(), dispatch_)
    {
        // connectionChanged(false) 只在主动断开/析构时发（瞬时掉线由 Handle 静默重连、不发
        // false；数据断流卡在重连由看门狗换斗重发兜着）。AutoConnection：worker → 主自动 queued。
        QObject::connect(&handle_, &HandleT::connectionChanged, this, &Device::onConnectionChanged);
        watchdog_.setSingleShot(true);
        QObject::connect(&watchdog_, &QTimer::timeout, this, &Device::restart);
    }

    // Handle 连断代理：UI 连接按钮 → open、断开按钮 → close（与谓词 isOpen 同族词汇）。
    bool open(const ParamType &params) { return handle_.start(params); }
    void close() { handle_.stop(); }

    // 层级不变量：加锁的前提是 Handle 已激活。公开：设备页据此显示连接状态。
    [[nodiscard]] bool isOpen() const noexcept override { return handle_.isOpen(); }

    // [主] 命令组连发口（**对外唯一的发送入口**）：先验 `canEngage(lock)`——锁对（空闲，或出示的正是持有者的令牌）
    // 且设备已连接，才逐帧发出（2026-09-16 用户：直发不走收集器，但验锁照验；设备连上了才能发数据）。
    // 设备页不持锁，传空令牌 `{}` = "我不持锁"：空闲放行，被任务占着即拒（停止也拒——任务的停止走任务页）；
    // 协程持锁时出示本帧令牌。**拒发由本口记一条日志**（谁占着 / 没连上）并返 false，调用方不必各判各的。
    // run 自己的启动 / 看门狗重发 / 拆机停机不走本口，走私有小灶 rawSend——那几拍的锁 start 已验过，拆机则须在断联时照走。
    bool send(const QList<QByteArray> &commands, const std::weak_ptr<const DeviceLock> &lock) const
    {
        if (!canEngage(lock))
        {
            this->log().post(isOpen() ? QStringLiteral("设备正被「%1」占用，指令未下发").arg(holder())
                                      : QStringLiteral("设备未连接，指令未下发"));
            return false;
        }
        return rawSend(commands);
    }

    // [主] 启动一次 run：锁 + 闲双门 → ① 现造本次的斗并装状态 → ② 发启动 → ③ 起表。
    // 发败不拒（发不出 ≈ 掉线瞬间）：看门狗到点 restart 重发自愈，断联级联 stop 收场。
    // **check-then-store 而非 CAS**：转成非空的唯一写者就是本口（[主] 单线程），worker 与
    // teardown 只会把它写成空——故"读到空即可放心装"不存在竞态。
    //
    // **形参是两件词汇，不是一份组装好的状态**（2026-09-06）：收**斗的原型份额** + 完成回调，
    // 状态怎么装是本层内政（State 私有嵌套）。三条收益：
    //   · 下单方（族口 begin）不必认识 State——它只管交出两件词汇；
    //   · **现造落在唯一需要它的地方**：本次 run 的那只斗由本口照 `proto` 的指示区现造
    //     （`makeSelf`），`proto` 是别人的东西，本口自始至终只读它。于是"设备在跑的斗"与
    //     "下单方留着的原型"**结构性地不是同一只**——worker 写的那份没有第二个持有者，
    //     无从被外面看见、更无从被外面改；
    //   · 完成回调按值收 + move 入槽（不是 const&）：它是**转交**不是照原型复制，多一次
    //     std::function 拷贝就可能多一次堆分配。
    //
    // **收份额原物，不收解引用后的视图**（2026-09-12 改，本仓铁律"代客解引用害人害己"）：
    // 从前形参是 `const CollectorT &`，于是族口 `begin` 得写 `proto && this->start(*proto, …)`
    // ——**判空与解引用被推给了传递端**，而那正是禁令要挡的形状。空份额是"这单没下成"的正当
    // 回答（`collectorFor` 够不着时返的就是它），对它的响应理应写在**原语体内**：本口判空、返 false。
    [[nodiscard]] bool start(const std::shared_ptr<const CollectorT> &proto, DoneFn<CollectorT> done,
                             const std::weak_ptr<const DeviceLock> &lock)
    {
        // 空份额 = 压根没下成单（够不着 / 造斗失败）。与"被占 / 未连 / 正忙"同归一条拒收路。
        if (!proto || !canEngage(lock) || run_.load())
            return false;
        // **照原型的指示区现造一只干净的斗**——走 makeSelf 而不是拷贝构造：拷贝会把收集区
        // 一并复制（那是 worker 的地盘），而 makeSelf const，只读得到指示区。拷贝门已在
        // Collector 上封死，故这不是"建议"，是唯一编得过的写法（与 restart 同一扇门）。
        const auto st = std::make_shared<const State>(proto->makeSelf(), std::move(done));
        run_.store(st);                             // ① 装状态（斗 + 回调一体）
        rawSend(st->collector->buildStart());       // ② 发启动（锁上面刚验过，走小灶）
        if (const int ms = st->collector->timeoutMs(); ms > 0) // ③ 起表（非正 = 不设表）
            watchdog_.start(ms);
        return true;
    }

    // （**`order` 已删除，2026-09-09**：它曾把一只斗装订成 `StartFn` 闭包供非模板等待器持有。
    //  等待器改按族模板化之后，单据由行为变回数据——族口 `begin(斗份额, DoneFn, lock)` 直接转本
    //  层的 `start`，中间那支闭包与它的唯一工厂遂一并消失。详见 RunBase.h 文末的删除记录。）

    // [主] 停止 = 打断口（DeviceBase 虚口的落地）。撤除口径：唯打断路下发停机命令——交付是
    // 自然完成、拒收不是我们的锁段。验锁只 lockMatches 不含 isOpen（断联后拆机必须能走）：他人
    // 锁段一律无视（跨模块 kill 失效）；可反复调用（拆机各拍自幂等）——等待器的"撤单"
    // 正是靠这份幂等，对交付 / 取消 / 拒收回滚三条出路一视同仁。
    void stop(const std::weak_ptr<const DeviceLock> &lock) override
    {
        if (!lockMatches(lock)) // 验锁：锁不对不拆机
            return;
        teardown();
    }

private:
    // ── State：一次 run 的状态 = **在跑的那只斗 + 完成回调**，两员一体的裸聚合。
    //    **私有嵌套是设计**：run 状态怎么装是设备内政——运行层契约（RunBase.h）与下单件
    //    （族口 begin）的词汇里只有"一只斗 + 一个完成回调"两件，谁都不需要认识这个类型。
    //    （2026-09-06 由 RunBase.h 的公开 `RunState<C>` 内迁；那时它出现在 start 的形参表里，
    //    等于把内政写进了对外契约。）
    //
    // **不可变快照 + 整块换指针**（形制同 PcapConn::arp）：主线程从不原地改，只把新造好的整份
    // 换上去；worker 只 load 与 CAS。指向物 const 即"读者拿到的那份不会在脚下变"。
    // **注意 const 只到 State 本身**：里面那只斗的**指向物非 const**——收集区正是 worker 要写
    // 的。斗**必须经指针**在此落座，值持有会把这两层 const 叠到同一根轴上（State 的 const 会
    // 顺势把整只斗冻住，连收集区一起），而斗内部"const = 指示区 / 非 const = 收集区"那道分区
    // 更值钱。这一跳指针正是隔开两套 const 的绝缘层。
    //
    // **为什么是一个槽而不是两个**（2026-09-05 合并，前身是 [主]optional<RunState{spec,done}> +
    // atomic<shared_ptr<Collector>> 两员）：
    //   · 旧形制里"run 进行中"这件事**有两份账**，dispatch_ 遂需两道闸（CAS 摘桩 + 主线程
    //     takeRun），两道闸之间的语句顺序极其讲究、且顺序的理由一年后没人记得。合并成一槽后
    //     **只剩一道闸**：CAS 摘走状态即同时取得"投递权"与"结果所有权"。
    //   · 代价本以为是"teardown 再也插不进那个窗口（发不出 buildStop）"——复核后发现**那不是
    //     代价**：收场的 run 本就不发 buildStop（`~RunAwaiter` 只对 `!result()` 的单撤单、
    //     teardown 的 `if (run_)` 在交付后也已是假），旧形制在那个窗口里的行为其实是**掷硬币**
    //     （teardown 先到 = Aborted+buildStop，交付先到 = Ready+不发）。合并把它变成确定的
    //     "交付恒赢"——**删掉的是一个竞态相关的分支，不是丢掉一项保护**。
    struct State
    {
        std::shared_ptr<CollectorT> collector; // 指示区 const、收集区 [仅 worker] 可写
        DoneFn<CollectorT> done;               // 促发即交付（斗份额非空 = 成了，空 = 没成）
    };

    // [主] **私有小灶**：不验锁的连发，只给本层 run 自己用（启动 / 看门狗重发 / 拆机停机）——对外的 send 先验 canEngage
    // 再转到这里（2026-09-16）。逐帧直转 handle_.send、短路失败。空表恒真、零发送（"无命令"结构性不产生下行）；
    // 表内空词由 Handle::onTX 词长裁决，不归本口；未连接时 handle_.send 自己判空喊话、返 false。
    bool rawSend(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!handle_.send(cmd))
                return false;
        return true;
    }

    // [主] 拆机核心（验证归公有 stop，本口直通——断联级联自断亦走此）。可反复调用：
    // exchange 只有第一拍拿得到状态，此后恒空即恒 no-op。
    // **摘状态在发停机之前**：摘出即注销，此后 worker 的交付 CAS 必失败（桩已空），不会有第二
    // 条路再促发；而停机命令的材料就在手里那份局部状态上，摘早了也不影响。
    void teardown()
    {
        watchdog_.stop();                    // 停表
        const auto st = run_.exchange({});   // 摘状态 = 注销（一次性）
        if (!st)
            return;                          // 已拆完 / 本就没在跑
        rawSend(st->collector->buildStop()); // 停机命令（空表 = 无停机协议，零次循环；拆机不验锁，断联时照走）
        st->done({});                        // 促发：**空斗 = 没成**（局部份额持过整调）
    }

    // [主·看门狗到点] 检查状态在岗（run 已结 → 静默，残留自清、表单发不再走）→ 换新斗（顶替：
    // 旧斗死于其 worker CAS 失败；已在飞的旧斗投递不拦——run 未换代，晚到即正当交付）→ 重发
    // 启动命令 → 再起表。超时重试全程不出协程。
    void restart()
    {
        auto old = run_.load(); // ① 读现状（CAS 要可写 expected，故非 const——同 dispatch_ 那处）
        if (!old)
            return; // run 已结（交付 / 拆机）→ 静默，表不再起
        // ② 造新斗 + 拷回调 → 组一份**全新的不可变状态**（原地改 old 是不行的：worker 正读着它）。
        //    makeSelf() const 只读旧斗的指示区，与 worker 正在写的收集区不同内存，故可并发。
        auto next = std::make_shared<const State>(
            old->collector->makeSelf(), old->done);
        // ③ 比较并交换：**必须 CAS 不能 store**——若这中间 worker 已把状态摘走（交付）或
        //    teardown 已清空，store 会把一个已了结的 run **复活成僵尸**（无人再促发、无人再拆）。
        //    CAS 失败即那两件事之一已发生，本次重发作废，且**不再起表**。
        //    **首参是出参不是入参**：`compare_exchange_strong(T &expected, T desired)` 按非 const
        //    引用收它，**失败时把当时的实际值写回去**（那正是"失败即告诉你现在是什么"）。故
        //    `old` 不能是 const，且失败路的 `old` 已被改写成现值、绝不可再用——本口失败即返回，
        //    此后只读 next，故直接把 old 交出去即可，不必另立一个只为过一遍类型的局部量。
        if (!run_.compare_exchange_strong(old, next))
            return;
        rawSend(next->collector->buildStart()); // ④ 重发启动命令（同一个 run，锁在 start 时已验）
        // ⑤ 起表——**非正时限即不设表**（NoWatchdogMs，见 RunBase.h）：结构上没有终点的 run
        // （连续运动）不存在"卡住"，起了表只会周期性停机重发。不起表 ⇒ 本口不再被触发，
        // 该 run 的唯一出路是取消 / 断联级联，正是那类 run 的语义。
        if (const int ms = next->collector->timeoutMs(); ms > 0)
            watchdog_.start(ms);
    }


    // [主] 断开级联槽：**先打断后解锁**——teardown 直通收本机 run（促发 Aborted，不借道令牌），
    // releaseLock 促令牌收协程当前等待（正等在别处时生效；已随促发收场则令牌亡、静默）。
    // 幂等；connected==true 只报一声（Device 不自启 run）。
    // **喊话统一在末尾一句**（2026-09-21 用户定 releaseLock 空判之后改成这样）：断开要喊的是
    // 「未连接」而不是「空闲」，那不是"锁态变了"的通知，故断开路走**静默的 dropLock**、
    // 由本口自己喊——一次，且喊在 run 与锁都收拾干净之后（用户原话："connectionLost 时先处理锁
    // 和任务，然后发送信号携带未连接"）。此刻 isOpen 已假（Handle 下架先于告知），status() 自然对。
    // **本台的锁不经 releaseLock 遂不会重复喊**；而同一枚令牌名下的**其它**设备，会在这里摇铃
    // 促成的协程收尾时各自经归还回执喊自己的「空闲」——那几声是它们自己的锁真放了。
    void onConnectionChanged(bool connected)
    {
        if (!connected)
        {
            teardown();       // 先打断本机 run（促发 Aborted，不借道令牌）
            this->dropLock(); // 后解锁：静默摘锁 + 摇铃（收协程当前的等待）
        }
        emit this->statusChanged(this->status()); // 连上「空闲」/ 断开「未连接」
    }

    // [worker] **常态化进料挂钩**（NVI 可变点：私有虚，默认原样交回）——与 run 无关，流上每一口
    // 都过，**有没有斗都照跑**。设立理由：斗只在 run 期间存在（状态槽空则下面一行就
    // 返回），而某些型号侧需求是常态的——云台的实时角度回显就是：它不该只在采集期间才有。
    // 那类需求从前寄生在收集器里（SqafCollector 曾持状态栏、在 feed 里刷），既是层序倒置，
    // 也让"常态"实际上变成了"仅 run 期间"。
    // **它排在闲忙门之前**：有没有斗都照跑，型号侧自备所需的少量状态（如云台回显的滑窗）。成品
    // 消费不在本层——斗收齐了就交付，怎么消费归编排层（见下方 onCollected 的退役注）。
    // 住模板层而非 DeviceBase：签名虽不吃 CollectorT，但 dispatch_ 在本层，而**私有虚不可被派生
    // 类调用**（NVI 的可变点全私有虚，见纪律）——放 DeviceBase 就得开成 protected 虚，那既
    // 破 NVI 也破"protected 只放 const 数据"。同层声明同层调用，两条纪律都不必让步。
    //
    // **返回喂斗的那一口**（2026-09-13 用户裁定）：常态灶先解一遍，把斗要的东西交回，斗只做简单处理——
    // 从前常态灶与斗各解一遍同一帧。**类型随族**（2026-09-16）：返 `optional<FeedType>`，FeedType 取自
    // `CollectorT::Feed`——采集卡族是字节、云台族是位形。**空 = 这一口没有给斗的东西**，派发闭包遂不喂。
    // 交回的字节若是 `fromRawData` 视图（指向 Handle 的收包缓冲），只在本次同步派发期间有效——斗必须当场取值。
    // **默认实现，且不可纯虚**：派发在 Handle 工作线程上跑，而 Handle 是本层最后一个成员、
    // 派生层析构期间仍在跑——动态类型退回哪一层就派发到哪一层，纯虚即 purecall（判例"析构兜底
    // 路径上的虚函数不得纯虚"）。喂料是字节的族**默认原样交回**（采集卡族不做变换，DAQDevice 不必再写）；
    // 其余族默认不喂——云台族层以 final 覆写接管。
    [[nodiscard]] virtual std::optional<FeedType> onStream(const QByteArray &raw)
    {
        if constexpr (std::is_same_v<FeedType, QByteArray>)
            return raw; // 按值返回不深拷：Handle 交来的是 `fromRawData` 视图，拷一份仍指向同一块字节
        else
        {
            (void)raw;
            return std::nullopt;
        }
    }

    // **[2026-09-06] 原先此处有一口 `onCollected(shared_ptr<const CollectorT>)`**：交付当场
    // （主线程）把收齐的斗递给官邸，官邸就地投自家处理器。它整口退役，改由**编排层显式消费**
    // （采集卡族的 DAQDeviceBase::consume）。
    // **理由不是嫌它多余，是它拿不到该拿的东西**：一帧指向世界的哪个方向，是**云台的产物**；
    // 本口只递得出本设备这一只斗，朝向便只能靠别处塞进斗里（那就是 AcqMeta.world 与
    // ProfilePhase 的来路，也是它们被摘掉的原因）。而协程是全栈**唯一同时握着两只斗**的地方，
    // 消费点搬到那里，朝向就从正确的源头流过来了。
    // **两处代价，自觉接受**：① 投帧从"本层保证"变成"编排层负责"，协程忘了写就丢帧；
    // ② 时序从"交付当场、促发之前"变成"协程恢复之后"——但那条不变量（本帧的处理排在下一个
    // run 之前）反而更直白了：它现在由协程体的语句序保证，不再需要注释论证。

    // [worker] 裁决派发闭包（注入 handle_ 当其 onData，声明必须先于 handle_）。
    // 常态旁路 → 喂 + 判齐一口 → **CAS 摘状态（唯一一道闸）** → 携状态投递主线程（停表 +
    // 型号侧消费 + 促发全在主线程：表是 [主] 资产）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        // ① 常态旁路：先于闲忙门，没在跑也照跑；交回的是**喂斗的那一口**（空 = 没有给斗的）
        const auto fed = onStream(raw);
        if (!fed)
            return;
        auto st = run_.load();      // ② 状态促取：空 = idle 丢（CAS 要可写 expected，故非 const）
        if (!st || !st->collector->feed(*fed)) // ③ 喂 + 判齐一口：false = 未齐继续收（本闭包是喂料的使用端，解引用归这里）
            return;
        // ④ **一道闸**：CAS 摘状态 = 同时取得"投递权"与"这次 run 的结果所有权"。
        //    失败 = 状态已易主（看门狗换斗顶替 / teardown 清空），本斗已废、不投递（失败路
        //    expected 已被改写成现值，绝不可再用）。成功即独占：此后 worker 见空槽即 idle，
        //    份额上行后使用端只读零竞态由此奠基。
        //    **旧形制在此处是两道闸**（摘桩 + 主线程 takeRun），两闸之间的语句顺序极讲究而
        //    理由难记；合并成单槽后那份精妙一并消失——摘走就是全拿走。
        if (!run_.compare_exchange_strong(st, {}))
            return;
        QMetaObject::invokeMethod(
            this,
            [this, st] // 携状态投递（CAS 一次性 ⇒ 同一份状态恒至多一次投递）
            {
                // [主] 至此无需再对账：状态已在 worker 那一拍被摘净，本闭包持的是独一份。
                watchdog_.stop(); // 停表（幂等）
                // 促发：**斗份额**原物递交（零解引用）。促发即交付，本层到此为止——成品怎么
                // 消费归编排层（见上面 onCollected 的退役注），本层不再有第二个挂钩。
                st->done(st->collector);
            },
            Qt::QueuedConnection);
    };

    // [主写 / worker 读+摘] 当前 run 的状态**单槽**：在岗 ⟺ run 进行中；CAS 摘出即注销。
    // **不可变快照 + 整块换指针**：谁都不原地改指向物，主线程换新的、worker 摘空的（见上面的
    // State 注）。这一个槽取代了旧形制的 [主]optional<状态> + atomic<斗> 两份账。
    std::atomic<std::shared_ptr<const State>> run_;

    QTimer watchdog_; // [主] 看门狗：单发，到点 restart（换斗重发，不促醒协程）

    // 必须是本类最后一个成员（销毁序即停机序）：~HandleT 自己 stop()（join worker），
    // 声明在最后 = 第一个亡 = worker 先 join，run_ / dispatch_ 才随后亡——挪动本成员
    // 即重开"worker 还在跑而桩已亡"的 UAF 窗口。
    // （dispatch_ 反过来必须声明在本成员之前：ctor 要把它转交 Handle 当 onData。）
    HandleT handle_;
};

// 具体设备（官邸 final 子类 HfnlDevice / SqafDevice）连同各自的 Handle / 族级词汇定义在
// 各自的 <XxxDevice.h> 里；族根别名已退役（模板层按型号规格参数化，族基不可用于启动 run）。

// ============================================================
// **RunItem 已于 2026-09-06 整类退役**（原住此处）。它曾是"一次 run 的句柄"，装三样：
// 启动闭包 / 停机转发 / 结果寄存槽。三样如今各归其主：
//   · 启动闭包 —— 造它的活收进 Device::order（分族后族口也要造，骨架不能留三份）；
//   · 停机转发 —— stop 本就是 DeviceBase 的虚口，本件那层只是皮；
//   · 结果槽   —— **它从来不属于本件**（老注里就写着"语义上不属本件，是编排层的账"），
//                 寄存在此只为免掉一份平行结果表。那份扭曲正是本件最后还活着的理由。
// 三样一散，剩下的就是一对 (设备, 启动闭包)——那已不是"件"，是一份**下单单据**，遂并进编排层
// 成 RunOrder（见 DeviceCoro.h），结果改由 await_resume 带回。
// **RunOrder 与 StartFn 又于 2026-09-09 一并退役**：等待器改按族模板化（`RunAwaiter<族基>`），
// 族基本身就是可存的类型，单据遂由"设备 + 一支擦除闭包"变回"设备 + 一只族斗份额"——纯数据，
// 内嵌成 `RunAwaiter<F>::Order`，连独立类型都不必是。删除记录见 RunBase.h 文末。
// 顺带一处收益：诸铃从前捕的是协程帧上具名局部量的地址（`&self`），其安全性要靠"地址恒稳 +
// 本体寿命盖过一切铃"两段论证；如今结果住在等待器与诸铃共持的份额里，寿命成了形式属性。
// ============================================================
