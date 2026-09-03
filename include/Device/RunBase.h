#pragma once
#include <concepts>
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// RunBase.h — 一次 run 的词汇底座：两个契约基类（Collector 判齐 / RunSpec 参数）+ 配套
// 机制词（DoneFn 完成回调 / DeviceLock 锁令牌 / RunState 状态单槽 / RunSpecLike 钉扣）。
// 与邻居分层：HandleBase.h = 连接层契约，本文件 = 运行层契约，DeviceBase.h = 设备层实现，
// DeviceCoro.h = 协程编排层。
// （旧名 UniqueFn.h：那时装的是自制不可拷贝回调族，早已整族退役，仅文件名滞留至今。）
//
// 两条支柱：
// ① **参数 / 收集分家**：RunSpec = 采集参数类（buildStart/buildStop/timeoutMs + makeCollector），
//    纯参数、[主] const、随 run 长持（Device 存着，看门狗重发 / 换斗全取材于它）；Collector =
//    收集器（feed 一口），makeCollector 现场造，一斗 = 一次尝试（换斗即重试）。
//    run 的身份在参数，不在斗。
// ② **run 状态住 Device**：run_ = optional<RunState>（**规格 + 完成回调**两员一体的聚合）
//    + collector_ 桩 + 看门狗表全是 Device 成员（见 DeviceBase.h）；状态在岗 ⟺ run 进行中，
//    摘出（Device::takeRun）即注销——两员一件摘净、促发即交付，one-shot 与注销是同一个动作，无独立
//    注销仪式、无两份账。
// ============================================================

// ── DeviceLock：锁令牌——身份（shared 壳控制块 = identity，设备 lockMatches 比对、weak 观测
//    的就是它）+ 一支**常量持有的取消槽份额**（出生即认领，终身不换手：本类无任何可变状态、
//    无 rearm）。
//    **槽只有一个，不是"常量槽 + 变量槽"两件东西**：本类的 slot_ 与 promise_type::cancel_ 是
//    **同一个 std::function 对象的两份 shared 份额**。"常量"说的是份额不换手，"变量"说的是槽
//    里那支铃每次挂起被换弹（唯一写者 = AwaiterBase::await_suspend，经 promise 的 arm 口）。
//    本类**不暴露任何写槽的口**，故"外人既改不了也拿不到"是结构事实，不是约定。
//    调锁 = 打断当前挂起的等待（谁调都行：断联级联 / 用户停 / ~DeviceCoro）；令牌可被多发促调，
//    故不自耗。协程出生即备一枚，从不试锁的裸跑协程也有——只是没有设备认识它，无人可调而已。
//    **打断路径全程不碰协程帧**（2026-09-02 读码复核）：
//        weak_ptr<DeviceLock> → promote → ring() → *slot_ → 铃 → Cell → resume
//    铃捕的是 weak_ptr<Cell>（在 await_suspend 里现造），**全栈无一处捕 promise 的 this**。
//    帧那一跳在四十七裁（槽改独立寿命）已消，直写在去解引用化（*p.cancel_ → p.arm()）已收。
//    槽是独立寿命的小格（令牌与协程各持一份），故令牌万一活过帧也只是读到一支过期的铃——铃只
//    弱观测等待器，调之即静默作废。悬空在此结构性不成立，不倚赖"谁先死"的论证。
class DeviceLock
{
public:
    // 槽由协程提供，恒非空（唯一建造点 = promise 的成员初始化：令牌与槽同生）。
    explicit DeviceLock(std::shared_ptr<std::function<void()>> slot) : slot_(std::move(slot)) {}

    // 断联级联 / 停止 → 打断当前挂起的等待。**具名而非 operator()**：本类恒经 shared_ptr 触及
    // （设备持 weak、协程持强），`(*p)()` 那种拼写既难读又是一次裸解引用，`p->ring()` 直陈其事。
    // 拷局部再调：促醒的协程可能同步开下一个 await 并当场改写槽——被调的那支铃必须持过整调。
    // 此处的 `*slot_` 是本类对**自家资源**的实现细节（且拷贝是必需的），不是代客解引用。
    void ring() const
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

// ── DoneFn：run 完成回调——**唯一实参 = 收齐的那只斗**（RunState 的一员）：交付路促发
//    (斗份额)、停止路促发 ({})。
//    **结局即载荷，不设两份账**：份额非空 ⟺ 这次 run 成了。二者恒完全相关（交付路的斗必非空
//    ——CAS 成功时 expected 不被改写；停止路必空），故再挂一枚结局枚举就是第二份账，两账一旦
//    打架谁也说不清以哪份为准。原 WaitStatus 四值遂整族消亡：Timeout 对 run 本就不可达（看门狗
//    内政化重试）、Rejected 压根不经本口（是等待器账本的出生态，且拒收在 RunItem::start 返
//    nullptr 的当场信息最全）、Ready / Aborted 即"份额非空与否"。
//    递的是份额不是成品：Device 摘桩后对斗**零解引用**（型号成品什么形制、要不要取，全归
//    使用端 —— 下行转型到具体收集器自取），机制层遂不认识任何成品类型。
//    寿命：CAS 摘桩后无写者、无第二持份者，份额一路只读上行，用完即亡。
using DoneFn = std::function<void(std::shared_ptr<const Collector>)>;

// ── RunSpec：采集参数类（命令 + 时限 + 造收集器）——纯参数侧、[主] const，与 Collector 分家：
//    Device 长持它（发 buildStart/buildStop、取 timeoutMs、经 makeCollector 换斗），一份参数喂
//    整个 run 的所有尝试。纯虚即强约束（组合拳之"类逼实现"半边）；型号知识全住具体规格（可拷
//    贝值类；建议 final——值持有下传派生即切片）。
template <std::derived_from<Collector> CollectorT>
class RunSpec
{
public:
    // 收集器型：由具体规格在继承时钉死（RunSpec<HfnlCollector>），派生自动继承本别名——
    // 钉扣 RunSpecLike 即靠它反查基类（对仗 Handle::ParamType / ConnType）。
    using CollectorType = CollectorT;

    // ── 命令 / 时限 [主]（纯函数纪律：同规格同输出）──
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;
    // 空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }
    // 看门狗周期 = 单次尝试时限 ms（含裕量）：到点未齐即换新斗重发——重试是 Device 内政，
    // 不出协程；重试环的出口 = 交付 / 用户停 / 断联级联。本口不是"重发节拍"以外的任何东西。
    [[nodiscard]] virtual int timeoutMs() const = 0;

    // ── 造斗 [主]：现场造一次尝试的收集器（换斗即重试）──
    // **本口能是纯虚，全靠基类被 CollectorT 参数化**："虚不能值协变"禁的是派生窄化返回型，
    // 而这里基类返回的就是具体收集器型本身，派生原样返回，协变从不发生。曾以为它只能靠使用
    // 端 duck-typing 逼出来（旧 RunSpecLike 的 requires 块 / 后来 Device 里的 static_assert），
    // 那是把契约的一口漏在注释里——官邸作者打开本类应当看见全部四口。
    // 返值不是引用：一斗 = 一次尝试，每次必造新的（返 const& 会让多次尝试共用一斗）。
    // 建议具体收集器 final：值持有下传派生即切片，且 feed 热路径靠 final 去虚化直调。
    [[nodiscard]] virtual CollectorT makeCollector() const = 0;

protected:
    RunSpec() = default;  // 契约基类不单独成活
    ~RunSpec() = default; // 值持有恒具体型、无经基类销毁——非虚 + protected 封死裸删门
};

// ── RunState<SpecT>：一次 run 的状态 = **规格 + 完成回调**，两员一体的聚合。
//    Device 以 optional 值持有：**在岗 ⟺ run 进行中**，exchange 摘出即注销——两员一件摘净，
//    单账；无独立注销仪式。
//    刻意是**裸聚合**而非带方法的类：它先前继承 DoneFn 又转发四口规格方法（buildStart /
//    buildStop / timeoutMs / makeCollector），那层皮纯属过手——按"纯转发皮不留"，直接把两员
//    摊开给 Device 取材（run_->spec.buildStart() / run_->done(斗)）。
//    也不与 RunSpec 合并：那是**型号契约基类**，官邸派生它只为实现四个虚口；把机制字段（回调）
//    塞进契约会让实现者面对一个自己既不填也不该填的成员。
// ── 钉扣（组合拳之"assert"半边，对仗 HandleLike）：规格必须是 RunSpec 及其后续，且那份
//    继承已把收集器型钉死。别名由基类公布、派生自动继承，故此处一行反查即全部约束：漏写
//    makeCollector = 抽象类立不住（报在官邸自己的文件里），造错型 = 别名与基类对不上。
template <typename S>
concept RunSpecLike = std::derived_from<S, RunSpec<typename S::CollectorType>>;

template <RunSpecLike SpecT>
struct RunState
{
    SpecT spec;  // 型号知识：命令 / 时限 / 造斗（[主] 只读，随 run 长持）
    DoneFn done; // 完成回调：促发即交付（斗份额非空 = 成了，空 = 没成）
};
