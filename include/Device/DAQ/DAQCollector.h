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
// RxTime → QDateTime 的桥，供各型号 Collector 在接收有效数据时盖章。放在共用的 RxTime.h 里，等于让
// HandleBase / RunBase / GMBCollector 三个压根不碰 QDateTime 的头各背一份 `<QDateTime>`（RxTime.h 那头只指到这里）。
//
// 这一步也正是链条跨界的那一步：往上是**链路时刻**（RxTime，纯 chrono），往下是
// **Qt 的时间世界**（文件名 AcqSaver::fileStem/timeStem、风廓线信号的时间轴）。
// 云台族不跨这道界——它量的是时长，用 steady_clock。
//
// **必须显式降到毫秒**：QDateTime::fromStdTimePoint 的形参写死是
// `time_point<system_clock, milliseconds>`，而 MSVC 的 system_clock 走 100 ns 周期，
// 两者不是同一个类型、也不隐式转。独立成函数避免在各盖章点重复转换。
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

// 族基提供字节进料契约、时刻与消费上下文；谱的存储和 constFrame 由具体型号提供。
class DAQCollector : public Collector<QByteArray> // 喂料是字节：分片 / 包原样喂
{
public:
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

    // 帧时刻保留既有 protected 可变例外：仅型号 onFeed 写，完成后只读。
    QDateTime frameTime_; // 首包时由型号的 onFeed 写，此后只读

private:
    const DAQContext context_;
};

// 流水线中的具体类型必须属于本族，且工厂精确返回自身类型。
template <typename C>
concept DAQCollectorLike = std::derived_from<C, DAQCollector> && CollectorLike<C>;
