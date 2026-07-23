#pragma once
#include <concepts>
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// UniqueFn.h — 设备栈自制"不可拷贝 lambda"+ 运行词汇新底座。
// （底座先行：现行栈尚未迁入，接线前本文件零消费者——迁移点见各处注。）
//
// 两条支柱：
// ① 自制不可拷贝 lambda：拷贝权收口（拷贝门在签名根一次焊死；"重建"是唯一再造路，
//    构造实参必须重新递交捕获对象——重建权随捕获材料走，访问控制不靠域拦靠"有没有料"）
//    + 数据面开放（运行态既是可调用体又是对象——闭包给不了的第二张脸）。
// ② 组合拳（通用模式，对仗 Device 持 HandleT）：**钉扣**（模板口 assert——必须传本家族）
//    + **纯虚**（类内强约束——写不全接口连子类都成不了型，override 钉死签名）+ **模板值
//    持有**（消费端持具体类型：调用全程去虚化、SpecT 富接口留给等待器、rebuild 返 Self
//    值 [虚无值协变，这一口的强约束归钉扣]）。运行期多态只住 Device 必须擦除的那一窄面
//    （RunState 根——每包虚调用恰一次，与官邸虚 onRX 持平）。
// ============================================================

// ── 签名根：跨层类型擦除面。不可拷贝（全族封印在此一次）。析构非虚 + protected：本族
//    恒经 shared_ptr 流通，控制块在创建期焊死具体删除器，经基类裸指针销毁无门可走。
template <typename... ParamsT>
class UniqueFnBase
{
public:
    UniqueFnBase(const UniqueFnBase &) = delete;
    UniqueFnBase &operator=(const UniqueFnBase &) = delete;

    virtual void operator()(ParamsT... params) = 0;

protected:
    UniqueFnBase() = default;
    ~UniqueFnBase() = default;
};

// ── 捕获层：自制不可拷贝 lambda——捕获对象即闭包体，operator() 直调。可重复调
//    （锁令牌用它：断联级联每次促调都要能收当前等待，多发不得自耗）。
//    capture_ 私有无读口：材料不外泄，重建权随材料走。
// （锁令牌迁移点：DeviceBase.h 的 `DeviceLock = std::function<void()>` 改
//   `= UniqueFnBase<>`；promise 造牌 = make_shared<UniqueFn>(λ)。锁不带子类对象——
//   捕获层直接当锁体，不另立类。）
template <typename CaptureT, typename... ParamsT>
class UniqueFn final : public UniqueFnBase<ParamsT...>
{
public:
    explicit UniqueFn(CaptureT capture) : capture_(std::move(capture)) {}

    void operator()(ParamsT... params) override { capture_(params...); }

private:
    CaptureT capture_;
};

// ── RunSpec：一次运行的规格契约（运行参数 + 收集器合体）——组合拳之"类逼实现"半边：
//    纯虚即强约束。Device 模板参数 MetaT/RunT 与官邸虚 onRX 判齐口的接任者：型号知识
//    全住具体规格（可拷贝值类，随运行态走；建议 final——值持有下传派生即切片）。
//    并发墙即字段纪律：参数字段 const [主读]、收集字段 [仅 worker]——看门狗重发期
//    buildStart 与 feed 并发靠它。
class RunSpec
{
public:
    // ── 主动知识三口 [主]（纯函数纪律：同规格同输出）──
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;
    // 空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }
    // 重发节拍 ms（看门狗表长）。
    [[nodiscard]] virtual int expectedDurationMs() const = 0;

    // ── 收集三口 [仅 worker] ──
    // 进料；false = 本料无推进，跳过判齐（短路门）。
    virtual bool feed(const QByteArray &raw) = 0;
    // 判齐。
    [[nodiscard]] virtual bool completed() const = 0;
    // 摘成品（摘后斗清归实现；型号侧副作用 [盖帧时刻/投帧] 亦住此）。
    [[nodiscard]] virtual const QByteArray takeFrame() = 0;

    // （契约还有一口虚函数表达不了的：`SpecT rebuild() const` [主]——值语义重建，参数
    //   照抄 + 收集态清空，只许读 const 参数字段 [与在飞 worker feed 并发]。虚无值协变，
    //   这一口的强约束由 RunSpecLike 钉在模板口。）

protected:
    RunSpec() = default; // 契约基类不单独成活
    ~RunSpec() = default; // 值持有恒具体型、无经基类销毁——非虚 + protected 封死裸删门
};

// ── 钉扣（组合拳之"assert"半边，对仗 HandleLike）：必须是 RunSpec 及其后续，且兑现
//    值语义重建（rebuild 返 Self 值——虚口管不住的归此）。
template <typename S>
concept RunSpecLike = std::derived_from<S, RunSpec> &&
                      requires(const S s) { { s.rebuild() } -> std::same_as<S>; };

// ── RunState：Device 擦除面（唯一的运行期多态窄面——设备存弱桩具名它）。
//    交付口（签名根 operator()）：空帧 = 取消/断联，非空 = 判齐成品，交付与取消同门。
class RunState : public UniqueFnBase<const QByteArray>
{
public:
    // [worker] 判齐口：空 = 未齐（继续收），非空 = 成品帧（Device 随即摘桩 + 投弱交付）。
    [[nodiscard]] virtual QByteArray onRX(const QByteArray &raw) = 0;

    // [仅主] 拆引信：清空续体而不促调。弃桩必经——重建换新 rs 前先拆旧 rs 引信，否则
    // feeding 续命窗口里旧 rs 的晚到交付会打进已亡等待器（交付与看门狗同在主线程，拆完
    // 再弃即封死整个窗口）。
    virtual void disarm() = 0;

protected:
    RunState() = default;
};

// ── 中层：模板值持有具体规格（RunSpecLike 钉扣）。判齐编舞在此写死一次——值成员即
//    具体型，调用全程去虚化（零堆）；等待器经 spec() 拿 SpecT 富接口。
//    SpecT 与 CaptureT 对下层皆不可名状——重建权双重封死。
template <RunSpecLike SpecT>
class RunStateOf : public RunState
{
public:
    // 等待器创建口（捕获叶是私有实现细节，类型不外泄）。
    template <typename CaptureT>
    [[nodiscard]] static std::shared_ptr<RunStateOf> make(SpecT spec, CaptureT capture)
    {
        return std::make_shared<With<CaptureT>>(std::move(spec), std::move(capture));
    }

    [[nodiscard]] SpecT &spec() { return spec_; } // [主] 只碰 const 参数面（并发墙见 RunSpec 注）

    // [worker] 判齐编舞（全静态直调）：进料 → 无推进短路 → 判齐 → 摘成品。
    [[nodiscard]] QByteArray onRX(const QByteArray &raw) override
    {
        if (!spec_.feed(raw))
            return {};
        if (!spec_.completed())
            return {};
        return spec_.takeFrame();
    }

protected:
    explicit RunStateOf(SpecT spec) : spec_(std::move(spec)) {}

private:
    // 捕获叶：one-shot 续体——摘出先于调用（首次交付即闭包物理消失，晚到者摘到空即
    // 静默、零 this 触碰）。resume 恰一次仍由等待器 take 单门担保，本门管闭包不越寿。
    template <typename CaptureT>
    class With final : public RunStateOf
    {
    public:
        With(SpecT spec, CaptureT capture)
            : RunStateOf(std::move(spec)), capture_(std::move(capture)) {}

        void operator()(const QByteArray frame) override
        {
            if (auto once = std::exchange(capture_, std::nullopt))
                (*once)(frame);
        }

        void disarm() override { capture_.reset(); }

    private:
        std::optional<CaptureT> capture_; // 空 = 已交付 / 已拆引信
    };

    SpecT spec_; // 值持有：规格随运行态同生同灭（参数 const / 收集 worker——并发墙在字段上）
};
