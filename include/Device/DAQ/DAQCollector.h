#pragma once
#include <chrono>
#include <QDir>
#include <QMetaType>
#include <optional>
#include <utility>
#include "Algorithm/Geometry/GimbalModel.h"

#include "Device/Base/RunBase.h" // Collector 契约基类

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
    [[nodiscard]] RxTime frameTime() const noexcept { return frameTime_; }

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
    RxTime frameTime_{}; // 首包时由型号的 onFeed 写，此后只读

private:
    const DAQContext context_;
};

// 流水线中的具体类型必须属于本族，且工厂精确返回自身类型。
template <typename C>
concept DAQCollectorLike = std::derived_from<C, DAQCollector> && CollectorLike<C>;
