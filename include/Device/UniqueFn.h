#pragma once
#include <concepts>
#include <coroutine>
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// UniqueFn.h — 设备栈自制"加强版 lambda"+ 运行词汇新底座。
// （接线进行中：Device 层已迁入 [DeviceBase.h 双钉扣模板口 + DeviceCoro 锁侧]；
//   等待器改写与官邸 Spec 族随后——见各处迁移注。）
//
// 两条支柱：
// ① 加强版 lambda（不是给现成 lambda 套皮）：lambda = 捕获 + 函数体——自制版的捕获是
//    **真捕获对象**（数据，不必可调用：协程句柄、弱句柄……），函数体是**派生类的
//    invoke 实现**（取材于 capture_），派生类即 lambda 本体。一个名字两张脸：
//    **UniqueFn<void, ...> = 签名面**（无捕获纯调用面——跨层弱持/促调的锚点），
//    **主模板 = 捕获层**（拷贝门一次焊死 + one-shot 门，operator() 在此 final 定死）。
// ② 组合拳（通用模式，对仗 Device 持 HandleT）：**钉扣**（模板口 assert——必须传本家族）
//    + **纯虚**（类内强约束——写不全接口连子类都成不了型，override 钉死签名）+ **模板值
//    持有**（消费端持具体类型：调用全程去虚化、SpecT 富接口留给等待器、rebuild 返 Self
//    值 [虚无值协变，这一口的强约束归钉扣]）。**基类指针退位收官**：加强版 lambda 的捕获
//    来自外部具名值，"函数体内出生的无名闭包"**全栈出清**（promise 登记槽的 std::function
//    亦死——登记槽住进锁令牌捕获，弱持等待器侧具名取消函数）；热路全 final 去虚，唯一
//    虚派发余冷路取消 drain（经签名面促调）。
// ============================================================

// 前置声明（主模板 = 捕获层；void 特化 = 签名面）。
template <typename CaptureT, typename... ParamsT>
class UniqueFn;

// ── 签名面（UniqueFn<void, Params...>）：无捕获纯调用面——跨层弱持/促调的锚点
//    （"UniqueFn<void>"即家族的 void() 面：取消句柄词汇 weak_ptr<UniqueFn<void>>）。
//    不可拷贝（全族封印在此一次）。析构非虚 + protected：本族恒经 shared_ptr 流通，
//    控制块创建期焊死具体删除器，经基类裸指针销毁无门可走。
template <typename... ParamsT>
class UniqueFn<void, ParamsT...>
{
public:
    UniqueFn(const UniqueFn &) = delete;
    UniqueFn &operator=(const UniqueFn &) = delete;

    virtual void operator()(ParamsT... params) = 0; // 促调面（门形由捕获层 final 定死）

protected:
    UniqueFn() = default;
    ~UniqueFn() = default;
};

// ── 捕获层（主模板）：加强版 lambda 的根——capture_ 真捕获对象（私有，optional 存储：
//    **空 = 已耗，存量即状态**）+ one-shot 门（operator() **final**：一族一门，派生只写
//    函数体）。函数体经形参收捕获（invoke(optional<CaptureT>&, Params...) 原物递交——
//    派生不碰成员）：one-shot 路物理摘出先于调用（摘到局部再递入，执行期零成员触碰），
//    两路皆引用直递零拷贝零移动（按最严消费者假设：不可拷贝捕获亦通行）。
//    TODO: 现有实例（锁令牌 / 交付口 / 取消函数）皆无参——考虑把参数包固定死为不带参
//    （届时 ParamsT... 退役）。
template <typename CaptureT, typename... ParamsT>
class UniqueFn : public UniqueFn<void, ParamsT...>
{
public:
    // [仅主] 促调门（final，有肉）：空捕获恒静默（已耗）；one-shot 者摘出先于调用（摘到
    // 局部再执行——执行中再促调、this 亡皆零成员触碰）；可重复者借用成员直执行（促调
    // 站点铁律 promote-then-call [份额持过整个调用] 担保执行期 this 恒活）。
    // 门零解引用：optional 原物递交，剥皮归取材的函数体。
    void operator()(ParamsT... params) final
    {
        if (!capture_)
            return;
        if (oneShot_)
        {
            auto once = std::exchange(capture_, std::nullopt); // 摘出先于调用
            invoke(once, params...);
        }
        else
            invoke(capture_, params...);
    }

protected:
    UniqueFn(CaptureT capture, const bool oneShot) : capture_(std::move(capture)), oneShot_(oneShot) {}
    ~UniqueFn() = default;

    // [仅主] 换弹：重装捕获——可重复调形的登记口（one-shot 形禁用：已耗即终态，纪律
    // 申告）。protected 原语：换弹权是派生政策（DeviceLock 公开再曝；RunState 不曝 = 封死）。
    void rearm(CaptureT capture) { capture_ = std::move(capture); }

private:
    // 函数体（唯一虚口——纯虚即强约束：派生类必须写体；类皆 final，调用全程去虚化）。
    // 捕获以 optional 原物递入（**恒满入场**——判空归门，体零判空；剥皮归取材处）：
    // one-shot 收门先摘出的局部、可重复收成员本身——两路皆引用直递零拷贝零移动，
    // 引用形而非按值：按值在可重复路强制拷贝成员，破不可拷贝捕获。
    virtual void invoke(std::optional<CaptureT> &capture, ParamsT... params) = 0;

    std::optional<CaptureT> capture_; // 私有：空 = 已耗（存量即状态）；无读口，重建权随材料走
    const bool oneShot_;              // 出生属性：true = 首调即耗，false = 可重复调（锁令牌形）
};

// ── DeviceLock：锁令牌——**登记槽即捕获**：弱持"当前挂起等待的取消函数"（具体取消函数
//    住等待器侧 [AwaiterBase::Cancel]，强份额唯一在等待器——亡即弱过期，**注销是寿命
//    事实**）。函数体 = 弱促升 + 促调（等待器亡则静默；取消函数自带 one-shot 门）。
//    可重复调（断联级联每次促调都要能收当前等待，多发不得自耗）；换弹口 rearm 公开
//    （promise 的 enterAwait/exitAwait 消费——未持锁协程的 await 天然不可打断：登记槽
//    住令牌里，无锁即无 drain 路径，本位如此）。
//    原 promise 登记槽 std::function 成员死——全栈最后一个类型擦除闭包出清。
class DeviceLock final : public UniqueFn<std::weak_ptr<UniqueFn<void>>>
{
public:
    DeviceLock() : UniqueFn({}, /*oneShot=*/false) {} // 出生空槽（尚无等待）

    using UniqueFn::rearm; // 换弹权公开（锁的政策）

private:
    void invoke(std::optional<std::weak_ptr<UniqueFn<void>>> &slot) override
    {
        if (const auto fn = slot->lock()) // 恒满入场剥 optional；弱促升——等待器亡则静默
            (*fn)();
    }
};

// ── RunSpec：一次运行的规格契约（运行参数 + 收集器合体）——组合拳之"类逼实现"半边：
//    纯虚即强约束。Device 模板参数 MetaT/RunT 与官邸虚 onRX 判齐口的接任者：型号知识
//    全住具体规格（可拷贝值类，随运行态走；建议 final——值持有下传派生即切片）。
//    并发墙即字段纪律：参数字段 const [主读]、收集字段 [worker]（判齐摘桩后随队列投递
//    移交 [主] 取件）——看门狗重发期 buildStart 与 feed 并发靠它。
class RunSpec
{
public:
    // ── 主动知识三口 [主]（纯函数纪律：同规格同输出）──
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;
    // 空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }
    // 重发节拍 ms（看门狗表长）。
    [[nodiscard]] virtual int expectedDurationMs() const = 0;

    // ── 收集三口（feed / completed [仅 worker]；takeFrame 交付后 [主]）──
    // 进料；false = 本料无推进，跳过判齐（短路门）。
    virtual bool feed(const QByteArray &raw) = 0;
    // 判齐。
    [[nodiscard]] virtual bool completed() const = 0;
    // 摘成品——交付后 [主]：worker 判齐摘桩后收集面随队列投递移交主线程，等待器恢复后
    // 自取（await_resume 编舞）；取消路不得调用（worker 可能仍在喂）。摘后斗清归实现；
    // 型号侧副作用 [盖帧时刻/投帧] 落此或落 feed 判齐当场，归规格内政。
    [[nodiscard]] virtual const QByteArray takeFrame() = 0;

    // （契约还有一口虚函数表达不了的：`SpecT rebuild() const` [主]——值语义重建，参数
    //   照抄 + 收集态清空，只许读 const 参数字段 [与在飞 worker feed 并发]。虚无值协变，
    //   这一口的强约束由 RunSpecLike 钉在模板口。）

protected:
    RunSpec() = default;  // 契约基类不单独成活
    ~RunSpec() = default; // 值持有恒具体型、无经基类销毁——非虚 + protected 封死裸删门
};

// ── 钉扣（组合拳之"assert"半边，对仗 HandleLike）：必须是 RunSpec 及其后续，且兑现
//    值语义重建（rebuild 返 Self 值——虚口管不住的归此）。
template <typename S>
concept RunSpecLike = std::derived_from<S, RunSpec> &&
                      requires(const S s) { { s.rebuild() } -> std::same_as<S>; };

// ── RunState<SpecT>：运行态 = 规格 + 续体，一体可调用（加强版 lambda 具体形：捕获 =
//    类型擦除协程句柄 std::coroutine_handle<>，函数体 = 唤醒协程）。**交付口不携帧**：
//    促调即"到货 + 唤醒"，取件编舞归等待器 await_resume（disengage → canceled_ 判形 →
//    spec().takeFrame()——resume 与 await_resume 同步同栈、无事件循环插缝，撤除仍先于
//    恢复的后续逻辑）。取件权由次序担保：worker 判齐后先摘桩再投递，此后永不再碰本 rs
//    收集面，队列投递把收集面移交主线程。**取消亦经此门**（同门仲裁：onCanceled 置
//    canceled_ 后 (*rs)()——与队列中交付谁先进门谁算，await_resume 的 canceled_ 判形
//    挡住取件、收集面零触碰）。
//    **worker 投递纪律：先销强后投递**（弱桩一取两用 [促升源 + CAS expected] → 强份额
//    囚于块内、块尾即销 → CAS 摘桩 [返回值当门：失败 = 桩已易主，不投递——CAS 失败还会
//    把 expected 改写成新桩，绝不可再用它投递] → 投弱 [成功路 expected 原样]）——投递
//    可见时 worker 份额必已归零，旧 rs 的死期与等待器份额严格同步：交付先进主线程 =
//    同步停表杀等待器（超时不再来）；超时先跑 = 重建放份额旧 rs 当场亡（晚到促调
//    promote 必败）。重建弃桩零仪式——拆引信随之无雇主（disarm 已删）。
//    Device 以模板持有本具体型（RunStateLike 钉扣）：判齐口 feed 非虚、类 final 全程
//    去虚化，异型 rs 上桩编译期即死。SpecT 对下层不可名状——重建权随材料走。
template <RunSpecLike SpecT>
class RunState final : public UniqueFn<std::coroutine_handle<>>
{
public:
    using SpecType = SpecT; // 反查口（等待器经 DeviceT::RunStateType::SpecType 达规格型）

    // 等待器创建（挂起期造，句柄现成）；重建 = RunState(spec().rebuild(), 同一句柄)。
    RunState(SpecT spec, const std::coroutine_handle<> h)
        : UniqueFn(h, /*oneShot=*/true), spec_(std::move(spec)) {}

    [[nodiscard]] SpecT &spec() { return spec_; } // 参数面 [主] / 取件 [主·交付后]（并发墙见 RunSpec 注）

    // [worker] 判齐口（非虚——Device 模板持有本型直调）：进料 → 无推进短路 → 判齐。
    // 返回"齐没齐"：true = 齐（Device 随即先 CAS 摘桩、后投弱促调——帧不过手，取件归
    // 等待器恢复后自办）；false = 未齐（继续收）。
    [[nodiscard]] bool feed(const QByteArray &raw)
    {
        if (!spec_.feed(raw))
            return false;
        return spec_.completed();
    }

private:
    // 函数体：唤醒协程（one-shot 门在根——晚到促调打到空捕获静默，协程亡后句柄恒不再碰）。
    void invoke(std::optional<std::coroutine_handle<>> &h) override { h->resume(); }

    SpecT spec_; // 值持有：规格随运行态同生同灭（参数 const / 收集 worker——并发墙在字段上）
};

// ── 钉扣（Device 模板口用，对仗 HandleLike/RunSpecLike）：必须是 uniqueFn 家族的运行态
//    形（捕获 = 协程句柄，交付口经门促调）+ 判齐口形（feed 非虚，其契约由此钉住——
//    虚管不住的归钉扣）。
template <typename R>
concept RunStateLike = std::derived_from<R, UniqueFn<std::coroutine_handle<>>> &&
                       requires(R &r, const QByteArray &raw) {
                           { r.feed(raw) } -> std::same_as<bool>;
                       };
