#pragma once
#include <concepts>
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// UniqueFn.h — 设备栈的运行词汇底座（DoneFn / DeviceLock / RunSpec / Collector / RunState）。
// TODO(改名)：文件名已名不副实（现无 UniqueFn），待改名。
//
// 两条支柱：
// ① **参数 / 收集分家**：RunSpec = 采集参数类（buildStart/buildStop/timeoutMs + makeCollector），
//    纯参数、[主] const、随 run 长持（Device 存着，看门狗重发 / 换斗全取材于它）；Collector =
//    收集器（feed 一口），makeCollector 现场造，一斗 = 一次尝试（换斗即重试）。
//    run 的身份在参数，不在斗。
// ② **run 状态住 Device**：run_ = optional<RunState>（状态本身 = 完成回调 DoneFn 基类，
//    附着规格 = 状态携带的信息）+ collector_ 桩 + 看门狗表全是 Device 成员（见 DeviceBase.h）；
//    状态在岗 ⟺ run 进行中，摘出（exchange）即注销——回调与规格一件摘净、促发即交付，
//    one-shot 与注销是同一个动作，无独立注销仪式、无两份账。
// ============================================================

// ── DeviceLock：锁令牌——身份（shared 壳控制块 = identity，设备 lockMatches 比对、weak 观测
//    的就是它）+ 一支**常量持有的取消槽份额**（出生即认领，终身不换手：本类无任何可变状态、
//    无 rearm）。槽由协程建造并写入（每次挂起前换弹的是**槽里的内容**，不是本令牌）；令牌之于
//    设备只是一枚可调的身份牌——槽是私有的，外人既改不了也拿不到。
//    调锁 = 打断当前挂起的等待（Run 路 = 先撤单，末单促发；Sleep 路 = 直接交出生态并促醒）；
//    令牌可被多发促调，故不自耗。未持锁协程的 await 天然不可打断（无令牌 ⇒ 无人可调）。
//    **不碰协程帧**：槽是独立寿命的小格（令牌与协程各持一份），故令牌万一活过帧也只是读到一支
//    过期的铃——铃只弱观测等待器，调之即静默作废。悬空在此结构性不成立，不倚赖"谁先死"的论证。
class DeviceLock
{
public:
    // 槽由协程提供，恒非空（唯一建造点 = promise::acquire）。
    explicit DeviceLock(std::shared_ptr<std::function<void()>> slot) : slot_(std::move(slot)) {}

    // 断联级联 / 停止 → 打断当前挂起的等待。
    // 拷局部再调：促醒的协程可能同步开下一个 await 并当场改写槽——被调的那支铃必须持过整调。
    void operator()() const
    {
        if (const auto bell = *slot_)
            bell();
    }

private:
    // 常量成员：两扇赋值门自动焊死（态①）。份额不换手，槽的内容归协程写。
    const std::shared_ptr<std::function<void()>> slot_;
};

// ── Collector：收集器契约（**只有 feed 一口** [仅 worker]）——一次尝试的数据侧，由
//    RunSpec::makeCollector 现场造、Device 桩持有（建议 final：值持有下传派生即切片）。
//    线程交接：worker 判齐即 CAS 摘桩、此后不再触斗，判齐前的写经 invokeMethod 队列
//    happens-before 移交主线程只读——先摘后交，斗上全程单写者。
//
// **取件口不在契约里**（原 takeFrame 已删）：成品的形制是型号知识——帧型收集器攒出
// QByteArray，到位型收集器攒出的是实测角 / 时刻 / 统计量。把二者压进同一个"字节成品"
// 是有损硬凑（旧 SqafDevice 曾 reinterpret_cast 一个 double[4] 出来交差），且逼使用端
// 重解析。故：**契约只管判齐，取材归具体收集器自定读口**——Device 交付的是收集器份额
// 本身（见 DoneFn），判空 / 下行转型 / 取材全归使用端（代客解引用禁令）。
class Collector
{
public:
    // 进料 + 判齐一口 [worker]：true = 本料吃下后收齐（Device 随即 CAS 摘桩、投递交付）；
    // false = 未齐继续收。型号侧副作用 [盖帧时刻 / 投帧] 落判齐当场（返 true 的那次）。
    virtual bool feed(const QByteArray &raw) = 0;

protected:
    Collector() = default; // 契约基类不单独成活
    // 基类份额（shared_ptr<const Collector>）确会上行，但销毁恒经控制块记下的**具体删除器**
    // （make_shared<CollectorT> 时定死），从不经基类指针 delete——故非虚仍安全；protected
    // 继续封死裸删门（`delete (Collector *)p` 编不过）。
    ~Collector() = default;
};

// ── 钉扣：收集器必须是 Collector 及其后续。
template <typename C>
concept CollectorLike = std::derived_from<C, Collector>;

// ── DoneFn：run 完成回调——**唯一实参 = 收齐的那只斗**。RunState 的基类脸（状态本身即回调）：
//    交付路促发 (斗份额)、停止路促发 ({})。
//    **结局即载荷，不设两份账**：份额非空 ⟺ 这次 run 成了。二者恒完全相关（交付路的斗必非空
//    ——CAS 成功时 expected 不被改写；停止路必空），故再挂一枚结局枚举就是第二份账，两账一旦
//    打架谁也说不清以哪份为准。原 WaitStatus 遂退出 run 路（余 Sleep 专用，住 DeviceCoro.h）：
//    Timeout 对 run 本就不可达（看门狗内政化重试）、Rejected 压根不经本口（是等待器账本的出
//    生态，且拒收在 RunItem::start 返 nullptr 的当场信息最全）。
//    递的是份额不是成品：Device 摘桩后对斗**零解引用**（型号成品什么形制、要不要取，全归
//    使用端 —— 下行转型到具体收集器自取），机制层遂不认识任何成品类型。
//    寿命：CAS 摘桩后无写者、无第二持份者，份额一路只读上行，用完即亡。
using DoneFn = std::function<void(std::shared_ptr<const Collector>)>;

// ── RunSpec：采集参数类（命令 + 时限 + 造收集器）——纯参数侧、[主] const，与 Collector 分家：
//    Device 长持它（发 buildStart/buildStop、取 timeoutMs、经 makeCollector 换斗），一份参数喂
//    整个 run 的所有尝试。纯虚即强约束（组合拳之"类逼实现"半边）；型号知识全住具体规格（可拷
//    贝值类；建议 final——值持有下传派生即切片）。
class RunSpec
{
public:
    // ── 命令 / 时限 [主]（纯函数纪律：同规格同输出）──
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;
    // 空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }
    // 看门狗周期 = 单次尝试时限 ms（含裕量）：到点未齐即换新斗重发——重试是 Device 内政，
    // 不出协程；重试环的出口 = 交付 / 用户停 / 断联级联。本口不是"重发节拍"以外的任何东西。
    [[nodiscard]] virtual int timeoutMs() const = 0;

    // makeCollector：现场造一次尝试的收集器（型号知识现场衍生）。返回具体收集器（静态多态、
    // 值持有——虚无值协变），故不列虚函数、归钉扣 RunSpecLike 校验；建议返回 final 收集器。

protected:
    RunSpec() = default;  // 契约基类不单独成活
    ~RunSpec() = default; // 值持有恒具体型、无经基类销毁——非虚 + protected 封死裸删门
};

// ── 钉扣（组合拳之"assert"半边，对仗 HandleLike）：必须是 RunSpec 及其后续，且 makeCollector
//    现场造出 Collector。
template <typename S>
concept RunSpecLike = std::derived_from<S, RunSpec> &&
                      requires(const S &s) {
                          { s.makeCollector() } -> CollectorLike;
                      };

// ── RunState<SpecT>：一次 run 的状态 = **状态本身**（DoneFn 基类：完成回调，促发即交付）+
//    **状态携带的信息**（spec_ 可见成员：命令 / 时限 / 造斗）。Device 以 optional 值持有：
//    在岗 ⟺ run 进行中，exchange 摘出即注销——回调与规格一件摘净，单账。继承（而非组合）
//    的理由同派发面惯例：规格若藏进 std::function 捕获则 Device 取不了材，当子类可见成员才
//    取得出。
template <RunSpecLike SpecT>
class RunState final : public DoneFn
{
public:
    // 出生即武装：回调 + 规格一次到齐，不设空态（"无 run"的账归持有端 optional）。
    RunState(SpecT spec, DoneFn done) : DoneFn(std::move(done)), spec_(std::move(spec)) {}

    // ── 规格可见面（Device 直用：换斗 / 发令 / 起表）──
    [[nodiscard]] auto makeCollector() const { return spec_.makeCollector(); }
    [[nodiscard]] QList<QByteArray> buildStart() const { return spec_.buildStart(); }
    [[nodiscard]] QList<QByteArray> buildStop() const { return spec_.buildStop(); }
    [[nodiscard]] int timeoutMs() const { return spec_.timeoutMs(); }

private:
    SpecT spec_; // 状态携带的信息：可见成员，非 std::function 捕获（Device 得取得材）
};
