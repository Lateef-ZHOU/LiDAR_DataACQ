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

    // **公开析构**（虚性继自 QObject）：本类恰恰是**经基类的份额删除的**——族层 `DAQDevice` 以
    // `shared_ptr<DAQWorker<C>>` 持有它。**封门的判据随删除路径走**：若是值成员、从不经基类指针
    // 删除，它该是 protected 非虚（同 Collector / GMBDeviceBase）；所有权在族层的智能指针里，那一判
    // 就不成立。（shared_ptr 的删除器在造那一刻按**具体型**定死，故即便基类析构非虚也删得对；但门
    // 开着这件事本身仍得是自觉的判断，不该靠一个智能指针的实现细节兜底。）
    ~DAQWorker() override = default;

protected:
    DAQWorker() = default;
};
