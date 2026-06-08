#pragma once
#include <memory>
#include <QObject>
#include "LidarToolkit.h"

class ProcessTask;

// ============================================================
// FrameSaver — 落盘服务（同步）
//
// 是 FrameProcessor 的成员（所有权下层）。Processor 在 process() 末尾
// 同步调用 save() / onWindProfile()，IO 跑在 Processor 自己的 worker 线程上。
//
// 同步选择的依据：低帧率 LiDAR 数据流，IO 不会卡 Processor；省掉异步带来
// 的 task 生命期管理负担。
//
// 任何字段对 saver 都是只读：const shared_ptr<const ProcessTask>& 让
// saver 既不能 reset / 换指，也不能解引用修改 task 字段。
// ============================================================
class FrameSaver : public QObject
{
    Q_OBJECT
public:
    explicit FrameSaver(QObject *parent = nullptr) : QObject(parent) {}
    ~FrameSaver() override = default;

    // task->save == false 时直接返。
    void save(const std::shared_ptr<const ProcessTask> &task);

    // 风廓线快照落盘。
    void onWindProfile(const std::unique_ptr<const LidarToolkit::WindProfileResult> &result,
                       const QString &fileStem);

private:
    static void ensureDir(const QString &path);
};
