#pragma once
#include <chrono>
#include <QDateTime>

#include "Device/Base/RunBase.h" // Collector 契约基类

// ============================================================
// RxTime → QDateTime 的桥。**住在采集卡族**：它仅有的两个调用者是 HfnlCollector 与
// LidarQCollector 的首包盖章，本文件正是二者的最小公共祖先。放在共用的 RxTime.h 里，等于让
// HandleBase / RunBase / GMBCollector 三个压根不碰 QDateTime 的头各背一份 `<QDateTime>`（RxTime.h 那头只指到这里）。
//
// 这一步也正是链条跨界的那一步：往上是**链路时刻**（RxTime，纯 chrono），往下是
// **Qt 的时间世界**（文件名 AcqSaver::fileStem/timeStem、风廓线信号的时间轴）。
// 云台族不跨这道界——它量的是时长，用 steady_clock。
//
// **必须显式降到毫秒**：QDateTime::fromStdTimePoint 的形参写死是
// `time_point<system_clock, milliseconds>`，而 MSVC 的 system_clock 走 100 ns 周期，
// 两者不是同一个类型、也不隐式转。独立成函数只为这个 cast 不必在两个盖章点各写一遍。
// ============================================================
[[nodiscard]] inline QDateTime toQDateTime(const RxTime at)
{
    return QDateTime::fromStdTimePoint(std::chrono::time_point_cast<std::chrono::milliseconds>(at));
}

// ============================================================
// DAQCollector.h — **采集卡族的收集器标签**。与 GMBCollector.h 对仗，但**一个读口都没有**
// （成员只有收集区缓冲 buf_）——这不是没写完，是两族的消费拓扑本就不同：云台的产物（实测位形）
// 编排层要读，采集卡的产物（一帧谱）由官邸的 worker 消费，编排层原样递回来、一个字都不解。
//
// **那它凭什么存在？** 凭它是个**类型**。族口 consume 同时收两只斗：本卡这一帧与同一束的云台
// 斗。二者若都写成 `shared_ptr<const Collector>`，**传反了编译器一声不吭**——两个形参同型，
// 顺序错了要到运行期才以"静默丢帧"的形式暴露。各自钉上族标签之后，传反当场编不过。
// 空基类在此不是占位，它就是一个编译器替你查的标签。
//
// **它拦不住的那一种**：两张采集卡的斗都是 DAQCollector，故"A 卡的斗递给 B 卡的 consume"
// 过得了本关。那一层由族模板层里到具体收集器型的下行转型兜着（见 DAQDevice::consume）——
// 族级标签管"云台还是采集卡"，具体转型管"哪一张卡"，两道各管各的。
// ============================================================
class DAQCollector : public Collector<QByteArray> // 喂料是字节：分片 / 包原样喂
{
public:
    // 造一只同参数的新斗（换斗即重试）。形制与理由逐条同 GMBCollector::makeSelf。
    [[nodiscard]] virtual std::shared_ptr<DAQCollector> makeSelf() const = 0;

protected:
    DAQCollector() = default;
    // 非虚 + protected：与 Collector / GMBCollector 同判例——销毁恒经控制块记下的具体删除器，
    // 从不经本类指针 delete；protected 顺带把裸删门封死。
    ~DAQCollector() = default;

    // 门随 Collector：四扇全封——斗从出生就住堆上，只以份额示人（全文见 RunBase.h::Collector
    // 的封门注）。本层显式再写一遍是为了**说话算数**：特殊成员逐类判，光看基类看不出本层的态。
    DAQCollector(const DAQCollector &) = delete;
    DAQCollector &operator=(const DAQCollector &) = delete;
    DAQCollector(DAQCollector &&) = delete;
    DAQCollector &operator=(DAQCollector &&) = delete;

    // ── 收集区的缓冲 ──────────────────────────
    // [收包线程写；判齐后收包线程不再触斗，主线程只读] 两张卡恰好都是单缓冲：国实卡追加、国耀卡按偏移落位。
    // 用法各异，**共有的只是这一块字节**，故只把存放上提到族，不上提任何读写行为——本层自己一个字节都不读。
    // **这是对 NVI 纪律"基类 protected 只放 const 数据"的一次明确例外**（用户定）：这块缓冲本就是
    // 收集区，写者只有型号自己（onFeed）。云台族吃位形、用不着它，故住本族而不住根基类。
    // **是持有，不是继承 QByteArray**：斗不是一串字节，它有一串字节（借实现用组合）。
    QByteArray buf_;
};

// ── DAQCollectorLike：**采集卡族的收集器钉扣**，DAQDevice / DAQWorker 的模板口用它。
//    这一钉要紧在：`consume` 里那次到具体收集器型的下行转型，源头是
//    `shared_ptr<const DAQCollector>`——若 CollectorT 压根不在本族，那句 dynamic_pointer_cast 就
//    退化成一次**恒空的跨转型**，编译照过、每帧静默丢弃。
//    只要求"属于本族"，不合取 CollectorLike：具体收集器的 makeSelf 返的是族份额，不是自身型。
template <typename C>
concept DAQCollectorLike = std::derived_from<C, DAQCollector>;
