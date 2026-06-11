#pragma once
#include <memory>
#include <QString>
#include "LidarToolkit.h"

class ProcessTask;

// ============================================================
// FrameSaver — 落盘服务（全静态 + 异步，无状态）
//
// 没有任何状态可言 → 不需要实例、不继承 QObject，所有接口都是静态函数。
// 每次调用起一条 detached 线程跑磁盘 IO，立即返回，绝不阻塞 FrameProcessor
// 的 worker。要落盘的数据靠 shared_ptr / unique_ptr 按值捕获进线程，保活到
// IO 结束（vtkSmartPointer / QVector 等都随 task 一起延寿）。
//
// 低帧率 LiDAR：起线程开销可忽略；异步换来 worker 永不卡在磁盘 IO 上。
// 代价：detached 线程不 join，进程退出时若仍在写，文件可能截断——可接受。
// ============================================================
class FrameSaver
{
public:
    // task->save == false 直接返；否则起线程异步落盘这一帧。
    static void save(std::shared_ptr<const ProcessTask> task);

    // 风廓线快照异步落盘。
    static void saveWindProfile(std::unique_ptr<const LidarToolkit::WindProfileResult> result,
                                QString fileStem);

private:
    // [独立线程] 真正的 IO。
    static void doSave(const ProcessTask &task);
    static void doSaveWindProfile(const LidarToolkit::WindProfileResult &result, const QString &fileStem);
    static void ensureDir(const QString &path);
};
