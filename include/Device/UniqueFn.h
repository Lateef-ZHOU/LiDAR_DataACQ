#pragma once
#include <concepts>
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// UniqueFn.h — 设备栈的运行词汇底座（WakeFn 派发面 + RunSpec/Collector + RunWake 运行态 + DeviceLock）。
// TODO(改名)：文件名已名不副实（现无 UniqueFn），待改名。
//
// 两条支柱：
// ① **参数 / 收集分家**：RunSpec = 采集参数类（buildStart/buildStop/timeoutMs + makeCollector），
//    纯参数、[主] const；Collector = 收集器（feed/completed/takeFrame），由 makeCollector 现场造、
//    随运行态走。等待器持 RunSpec（发命令 / 取时限 / 造收集器），Device 只碰 Collector（喂料 /
//    掏帧）——wake 无须知道命令 / 时限。
// ② **派发面继承 std::function**：
//    · WakeFn = std::function<void(WaitStatus, QByteArray)>——唤醒派发的**基类脸**：投结局 +
//      成品帧。计时器 / 令牌各持一支小灶 lambda 弱观测这张脸（结局写死、促调），派发 lambda 藏
//      std::function 里 opaque 无妨；
//    · RunWake<Collector> : WakeFn——在派发脸上**附着 collector 可见成员**（feed/takeFrame）。
//      只有 Device 拿本类：std::function 把捕获封死拿不出，而 collector 是子类**普通成员**、Device
//      直接读——这就是派发面用继承（而非组合）的全部理由，也是唯一直接弱持 shared<RunWake> 者。
// 强份额唯一住等待器（shared<RunWake>）；观测三路皆弱：Device 持 weak<RunWake> 具体型（要掏
// collector），计时器 / 令牌各藏一个 weak（在小灶 lambda 捕获里，upcast 成 weak<WakeFn> 足矣）。
// 继承 std::function 无虚析构——全程 shared_ptr 托管、type-aware deleter 正确析构子类，从不裸
// delete，sound。
// ============================================================

// 一次等待的结局（等待器共用；令牌取消时直接投 Aborted，故 WaitStatus 住此底座层，高层
// DeviceCoro 经 include 链取用）：
//   Ready    — 外部把我唤醒了（数据收齐 / 交付）
//   Timeout  — 超时表到点（等待器自己的表）
//   Aborted  — 挂起中被打断（取消 / 断联）——撤除时需下发停机
//   Rejected — 压根没挂起成（上桩被拒 [被占 / 未连] / 发命令失败）——绝不下发停机（设备可能是别人的）
// 协程照结局决定 break / continue / co_return；撤除口径见等待器（仅 Aborted 下发停机）。
enum class WaitStatus
{
    Ready,
    Timeout,
    Aborted,
    Rejected,
};

// ── WakeFn：唤醒派发的基类脸——(结局, 成品帧)。三路唤醒都调它：
//    交付路 (*it)(Ready, frame) / 超时 (*it)(Timeout, {}) / 打断 (*it)(Aborted, {})。
//    派发 lambda（等待器现造）在里头做 one-shot（exchange 续体）+ 记结局/成品 + 恢复。
using WakeFn = std::function<void(WaitStatus, QByteArray)>;

// ── DeviceLock：锁令牌——身份（shared 壳控制块 = identity，设备 lockMatches 比对、weak 观测
//    的就是它）+ 取消派发。持一支**等待器现造的取消 lambda**（内弱持 wake_、默认投 Aborted）：
//    调锁即打断当前挂起的等待。**弱持判存、投什么结局都归 lambda 内**——DeviceLock 不碰 WakeFn
//    签名（对仗到点小灶交 QTimer::callOnTimeout，打断小灶交本类 rearm，两支同构唯结局异）。局部
//    f 持过整调 = promote-then-call（护 re-entrant rearm）。每 await 一次 rearm 换弹
//    （promise::enterAwait 消费）；未持锁协程的 await 天然不可打断（cancel_ 空 → 调锁静默）。
class DeviceLock
{
public:
    // 断联级联 / 停止 → 打断当前挂起的等待（令牌可被多发促调，故不自耗）。
    void operator()() const
    {
        if (const auto f = cancel_) // 拷局部再调：护 re-entrant rearm
            f();
    }
    // 换弹：登记当前 await 的取消 lambda（等待器现造，内弱持 wake_、默认投 Aborted）。
    void rearm(std::function<void()> cancel) { cancel_ = std::move(cancel); }

private:
    std::function<void()> cancel_; // 等待器给的取消派发；空 = 未持锁 / 无当前等待
};

// ── Collector：收集器契约（feed/completed [仅 worker]；takeFrame 交付后 [主]）——一次运行的
//    数据侧，由 RunSpec::makeCollector 现场造、随运行态走（建议 final：RunWake 值持有，下传派生
//    即切片）。并发墙即字段纪律：worker 独占喂料判齐，判齐摘桩后随队列投递移交 [主] 取件。
class Collector
{
public:
    // 进料 [worker]；false = 本料无推进，跳过判齐（短路门）。
    virtual bool feed(const QByteArray &raw) = 0;
    // 判齐 [worker]。
    [[nodiscard]] virtual bool completed() const = 0;
    // 摘成品——**交付后 [主]**：worker 判齐摘桩后，Device 在主线程 takeFrame 掏出、经派发
    // (*it)(Ready, frame) 塞回等待器；非交付路（超时 / 取消）不触及。摘后斗清归实现；型号侧
    // 副作用 [盖帧时刻 / 投帧] 落此或落 feed 判齐当场，归实现内政。
    [[nodiscard]] virtual const QByteArray takeFrame() = 0;

protected:
    Collector() = default;  // 契约基类不单独成活
    ~Collector() = default; // 值持有恒具体型、无经基类销毁——非虚 + protected 封死裸删门
};

// ── 钉扣：收集器必须是 Collector 及其后续。
template <typename C>
concept CollectorLike = std::derived_from<C, Collector>;

// ── RunSpec：采集参数类（命令 + 时限 + 造收集器）——纯参数侧、[主] const，与 Collector 分家：
//    等待器持它发 buildStart/buildStop、取 timeoutMs，并经 makeCollector 现场造本次收集器。纯虚
//    即强约束（组合拳之"类逼实现"半边）；型号知识全住具体规格（可拷贝值类，随运行态走；建议
//    final——等待器值持有下传派生即切片）。
class RunSpec
{
public:
    // ── 命令 / 时限 [主]（纯函数纪律：同规格同输出）──
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;
    // 空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }
    // 本次等待的超时时限 ms（含裕量）：到点仍未齐即判超时，等待器如实上报——重试与否归协程
    // （局部死循环重来一轮）。不是"重发节拍"：本口不产生任何重发。
    [[nodiscard]] virtual int timeoutMs() const = 0;

    // makeCollector：现场造本次运行的收集器（型号知识现场衍生）。返回具体收集器（静态多态、
    // 值持有——虚无值协变），故不列虚函数、归钉扣 RunSpecLike 校验；建议返回 final 收集器。

protected:
    RunSpec() = default;  // 契约基类不单独成活
    ~RunSpec() = default; // 值持有恒具体型、无经基类销毁——非虚 + protected 封死裸删门
};

// ── 钉扣（组合拳之"assert"半边）：必须是 RunSpec 及其后续，且 makeCollector 现场造出 Collector。
//    规格无需自重建——重来一轮 = 调用点现造新规格（新收集器天生干净），故此扣只钉血脉 + 造口。
template <typename S>
concept RunSpecLike = std::derived_from<S, RunSpec> &&
                      requires(const S &s) {
                          { s.makeCollector() } -> CollectorLike;
                      };

// ── RunWake<CollectorT>：运行态句柄 = 派发脸（WakeFn）+ collector（可见成员）。
//    **派发**藏在 std::function 基类里（等待器现造的 dispatch lambda：one-shot exchange 续体 +
//    记结局/成品 + 恢复）；**collector** 是本类普通成员，Device 直接读（feed/takeFrame）——不藏
//    std::function 捕获里，这是继承 std::function 的全部理由。命令 / 时限归 RunSpec（等待器持），
//    本类不碰。值持有 collector_：收集器随本对象同生同灭。
template <CollectorLike CollectorT>
class RunWake final : public WakeFn
{
public:
    using CollectorType = CollectorT; // 反查口（Device::RunWakeType::CollectorType）

    // 等待器创建：收集器 move 入（spec.makeCollector() 现造）+ 派发 lambda 移交 std::function 基类。
    RunWake(CollectorT collector, WakeFn dispatch)
        : WakeFn(std::move(dispatch)), collector_(std::move(collector)) {}

    // [worker] 喂 + 判齐（Device 模板直调）：进料 → 无推进短路 → 判齐。true = 齐（Device 随即
    // CAS 摘桩、主线程 takeFrame 掏出经派发塞回）；false = 未齐继续收。
    [[nodiscard]] bool feed(const QByteArray &raw) { return collector_.feed(raw) && collector_.completed(); }
    // [主·交付后] 摘成品（Device 在投递 lambda 里掏，塞进 (*it)(Ready, frame)）。
    [[nodiscard]] QByteArray takeFrame() { return collector_.takeFrame(); }

private:
    CollectorT collector_; // 可见成员，非 std::function 捕获（Device 得掏得出）
};

// ── 钉扣（Device 模板口用，对仗 HandleLike/RunSpecLike）：必须是 WakeFn 派发脸的运行态形
//    （继承 WakeFn）+ 收集口形（feed/takeFrame 供 Device 喂料 + 掏帧）。
template <typename R>
concept RunWakeLike = std::derived_from<R, WakeFn> &&
                      requires(R &r, const QByteArray &raw) {
                          { r.feed(raw) } -> std::same_as<bool>;
                          { r.takeFrame() } -> std::same_as<QByteArray>;
                      };
