#pragma once
#include <memory>
#include <optional>
#include <QDir>
#include <QObject>
#include <QString>

#include "Algorithm/Geometry/GimbalModel.h"       // WorldModel（朝向的那一半）
#include "Device/DAQ/DAQCollector.h" // 本族收集器标签（斗的那一半）

// 型号处理器兼 Qt 队列接收上下文；只接具体完成帧，消费上下文从帧读取。
// 接收投递由设备的 onConsume 信号连接完成，worker 不持设备引用。
template <DAQCollectorLike C>
class DAQWorker : public QObject
{
public:
    // [工作线程] 完整帧与其不可变上下文；只读 double 成品，执行反演、出图和保存。
    virtual void operator()(const std::shared_ptr<const C> &self) = 0;

    // DAQDevice 以 unique_ptr<DAQWorker<C>> 独占，经基类删除具体处理器，故保持公开虚析构。
    // 设备在释放处理器之前同步停止处理线程，排队消息只共享只读 Collector。
    ~DAQWorker() override = default;

protected:
    DAQWorker() = default;
};
