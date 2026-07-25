#pragma once
#include <concepts>
#include <coroutine>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// UniqueFn.h — 设备栈自制"加强版 lambda"+ 运行词汇新底座。
// （接线进行中：Device 层与等待器族已迁入；官邸 Spec 族随后——见各处迁移注。）
//
// 两条支柱：
// ① 加强版 lambda（不是给现成 lambda 套皮）：lambda = 捕获 + 函数体——自制版的捕获是
//    **真捕获对象**（数据，不必可调用：协程句柄、弱句柄……），函数体是**派生类的
//    invoke 实现**（取材于 capture_），派生类即 lambda 本体。一个名字两张脸：
//    **UniqueFn<void, ...> = 签名面**（无捕获纯调用面 = DeviceLock/RunState 的可调用基，
//    operator() 虚锚），**主模板 = 捕获层**（拷贝门一次焊死 + one-shot 门，operator() 在此
//    final 定死）。
// ② 组合拳（通用模式，对仗 Device 持 HandleT）：**钉扣**（模板口 assert——必须传本家族）
//    + **纯虚**（类内强约束——写不全接口连子类都成不了型，override 钉死签名）+ **模板值
//    持有**（消费端持具体类型：调用全程去虚化，SpecT 的富接口原样留给等待器）。
//    虚管不住的（返 Self 值之类）才归钉扣的 requires 子句。捕获来自外部具名值：热交付路
//    （RunState 促调）全 final 去虚、零类型擦除。唯一的类型擦除落在冷取消路——取消函数用
//    std::function<void()>（weak 要跨所有等待器持同一种类型，裸 lambda 类型各异指不了，只有
//    std::function 这个"统一可指类型"担得起），冷路一处认了。
// ============================================================

// 前置声明（主模板 = 捕获层；void 特化 = 签名面）。
template <typename CaptureT, typename... ParamsT>
class UniqueFn;

// ── 签名面（UniqueFn<void, Params...>）：无捕获纯调用面 = DeviceLock/RunState 的可调用基
//    （operator() 虚锚，两级拆分让派生只填函数体）。不可拷贝（全族封印在此一次）。析构非虚
//    + protected：本族恒经 shared_ptr 流通，控制块创建期焊死具体删除器，经基类裸指针销毁
//    无门可走。
//    TODO(重抽)：无人再持 weak_ptr<UniqueFn<void>>（取消句柄改走 std::function），两级 void
//    特化可评估是否收拢成单层。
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

// ── DeviceLock：锁令牌——**登记槽即捕获**：**按值**持"当前挂起等待的取消 lambda"
//    （std::function<void()>）。取消 lambda 自弱持等待器侧的 wake_ 哨兵、内含 promote-or-silence
//    ——**安全在 lambda 内**：等待器亡 → 哨兵亡 → 促调即静默。故令牌无需弱观测（按值存下即可，
//    非 weak）；空 std::function = 未登记。
//    可重复调（断联级联每次促调都要能收当前等待，多发不得自耗）；换弹口 rearm 公开
//    （promise 的 enterAwait 消费——未持锁协程的 await 天然不可打断：登记槽住令牌里，无锁即无
//    drain 路径，本位如此）。
class DeviceLock final : public UniqueFn<std::function<void()>>
{
public:
    DeviceLock() : UniqueFn({}, /*oneShot=*/false) {} // 出生空槽（空 std::function）

    using UniqueFn::rearm; // 换弹权公开（锁的政策）

private:
    void invoke(std::optional<std::function<void()>> &fn) override
    {
        // 拷至局部再调（by-value 版的 promote-then-call）：护住"取消恢复途中协程再挂起、
        // enterAwait 重写 capture_"这一 re-entrant 改写——局部副本不受影响。冷路一拷（SSO 无堆）。
        if (const auto local = *fn) // 恒满入场剥 optional；空 = 未登记
            local();
    }
};

// ── RunSpec：一次运行的规格契约（运行参数 + 收集器合体）——组合拳之"类逼实现"半边：
//    纯虚即强约束。Device 模板参数 MetaT/RunT 与官邸虚 onRX 判齐口的接任者：型号知识
//    全住具体规格（可拷贝值类，随运行态走；建议 final——值持有下传派生即切片）。
//    并发墙即字段纪律：参数字段 const [主读]、收集字段 [worker]（判齐摘桩后随队列投递
//    移交 [主] 取件）——超时/取消路的 buildStop 与在飞 feed 并发靠它。
class RunSpec
{
public:
    // ── 主动知识三口 [主]（纯函数纪律：同规格同输出）──
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;
    // 空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }
    // 本次等待的超时时限 ms（含裕量）：到点仍未齐即判超时，等待器如实上报——重试与否归
    // 协程（局部死循环重来一轮）。不是"重发节拍"：本口不产生任何重发。
    [[nodiscard]] virtual int timeoutMs() const = 0;

    // ── 收集三口（feed / completed [仅 worker]；takeFrame 交付后 [主]）──
    // 进料；false = 本料无推进，跳过判齐（短路门）。
    // 重试轮次之间不共享斗（新一轮新规格，斗天生干净）——但上轮的残包若仍在路上会喂进
    // 新斗，判齐对此的鲁棒性归实现（首建/接机观察点）。
    virtual bool feed(const QByteArray &raw) = 0;
    // 判齐。
    [[nodiscard]] virtual bool completed() const = 0;
    // 摘成品——交付后 [主]：worker 判齐摘桩后收集面随队列投递移交主线程，等待器恢复后
    // 自取（await_resume 编舞）；非交付路（超时 / 取消）不得调用——桩未摘，worker 可能
    // 仍在喂。摘后斗清归实现；型号侧副作用 [盖帧时刻/投帧] 落此或落 feed 判齐当场，归
    // 规格内政。
    [[nodiscard]] virtual const QByteArray takeFrame() = 0;

protected:
    RunSpec() = default;  // 契约基类不单独成活
    ~RunSpec() = default; // 值持有恒具体型、无经基类销毁——非虚 + protected 封死裸删门
};

// ── 钉扣（组合拳之"assert"半边，对仗 HandleLike）：必须是 RunSpec 及其后续。规格无需自
//    重建——重来一轮 = 调用点现造新规格（新斗天生干净），故此扣只钉血脉、不钉值语义重建口。
template <typename S>
concept RunSpecLike = std::derived_from<S, RunSpec>;

// ── RunState<SpecT>：运行态 = 规格 + 续体，一体可调用（加强版 lambda 具体形：捕获 =
//    类型擦除协程句柄 std::coroutine_handle<>，函数体 = 唤醒协程）。**交付口不携帧**：
//    促调即"到货 + 唤醒"，取件编舞归等待器 await_resume（撤除 → 判形 → spec().takeFrame()
//    ——resume 与 await_resume 同步同栈、无事件循环插缝，撤除仍先于恢复的后续逻辑）。
//    取件权由次序担保：worker 判齐后先摘桩再投递，此后永不再碰本 rs 收集面，队列投递把
//    收集面移交主线程。
//    **本门是等待器三路唤醒的唯一仲裁**（one-shot）：交付 [worker 投弱促调] / 超时
//    [等待器自带表] / 取消 [锁令牌] 谁先进门谁算，后到者打到空捕获静默。"是哪一路"的
//    记号由等待器在进门前写好——交付路不碰等待器，故默认形即它的记号（见 DeviceCoro.h
//    RunAwaiter）；非交付路一律不得取件（桩未摘，worker 可能仍在喂）。
//    **worker 投递纪律：先销强后投递**（弱桩一取两用 [促升源 + CAS expected] → 强份额
//    囚于块内、块尾即销 → CAS 摘桩 [返回值当门：失败 = 桩已易主，不投递——CAS 失败还会
//    把 expected 改写成新桩，绝不可再用它投递] → 投弱 [成功路 expected 原样]）——投递
//    可见时 worker 份额必已归零，旧 rs 的死期与等待器份额严格同步：交付先进主线程 =
//    同步停表杀等待器（超时不再来）；超时先跑 = 重建放份额旧 rs 当场亡（晚到促调
//    promote 必败）。
//    Device 以模板持有本具体型（RunStateLike 钉扣）：判齐口 feed 非虚、类 final 全程
//    去虚化，异型 rs 上桩编译期即死。SpecT 对下层不可名状——重建权随材料走。
template <RunSpecLike SpecT>
class RunState final : public UniqueFn<std::coroutine_handle<>>
{
public:
    using SpecType = SpecT; // 反查口（等待器经 DeviceT::RunStateType::SpecType 达规格型）

    // 等待器创建（挂起期造，句柄现成）：规格 move 入，随本对象同生同灭。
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
