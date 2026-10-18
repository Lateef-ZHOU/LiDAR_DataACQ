#pragma once
#include <chrono>
#include <QDateTime>
#include <QDir>
#include <QMetaType>
#include <optional>
#include <utility>
#include "Algorithm/Geometry/GimbalModel.h"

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
    // fromStdTimePoint 交出的是 UTC 表示；落盘文件名与 JSON 里的时刻要与会话目录（currentDateTime，本机时区）同一口径，
    // 故在此转成本机时区——时刻本身不变，只换表示。
    return QDateTime::fromStdTimePoint(std::chrono::time_point_cast<std::chrono::milliseconds>(at)).toLocalTime();
}

// 一次采集的不可变消费上下文；重试照抄，完成帧自带处理与保存所需信息。
struct DAQContext
{
    std::optional<WorldModel> pose;
    std::optional<QDir> saveRoot;
    QString sessionDir;
    bool sync = false;
};

// 族基只用于请求/结果擦除。字节存储暂沿用现状；解析前移另行实施。
class DAQCollector : public Collector<QByteArray> // 喂料是字节：分片 / 包原样喂
{
public:
    // ── 取件口（两张卡共用；型号自己不另开）：**凑齐与否由料斗自答**——齐了给成品、没齐给空，判据只有
    // settled 一处（与判齐同一个谓词）。返值而非 const&：没齐那支是空的临时量；QByteArray 隐式共享，齐的那支
    // 只递引用计数、零深拷。字节怎么解读是型号的事（worker 自解）。
    [[nodiscard]] QByteArray frame() const { return settled() ? buf_ : QByteArray{}; }
    // 帧时刻——**本斗的产物**：首包那一拍由型号的 onFeed 盖章（取那块料的到料时刻）。落盘文件名 / 风羽图时间轴取它。
    [[nodiscard]] const QDateTime &frameTime() const noexcept { return frameTime_; }

    [[nodiscard]] const DAQContext &context() const noexcept { return context_; }

protected:
    explicit DAQCollector(DAQContext context = {}) : context_(std::move(context)) {}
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
    // 用法各异，**共有的是这一块字节与"齐了才是成品"**，故上提的是存放、取件口 frame() 与帧时刻的存放——本层仍不解读
    // 一个字节。
    // **这是对 NVI 纪律"基类 protected 只放 const 数据"的一次明确例外**（用户定）：这块缓冲与帧时刻本就是
    // 收集区，写者只有型号自己（onFeed）。云台族吃位形、用不着它，故住本族而不住根基类。
    // **是持有，不是继承 QByteArray**：斗不是一串字节，它有一串字节（借实现用组合）。
    QByteArray buf_;
    QDateTime frameTime_; // 首包时由型号的 onFeed 写，此后只读

private:
    const DAQContext context_;
};

// 流水线中的具体类型必须属于本族，且工厂精确返回自身类型。
template <typename C>
concept DAQCollectorLike = std::derived_from<C, DAQCollector> && CollectorLike<C>;
