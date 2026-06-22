#pragma once
#include <cmath>
#include <memory>
#include <thread>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QString>
#include <QTextStream>
#include "LidarToolkit.h"

class ProcessTask; // 前向声明：save/doSave 的实现放 FrameProcessor.h（ProcessTask 完整定义之后）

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

// ============================================================
// FrameSaver — inline 实现（合并自 FrameSaver.cpp，header-only）
//
// 注：save / doSave 依赖 ProcessTask 完整定义，而 FrameSaver.h 与 FrameProcessor.h
// 互为前向（FrameProcessor.h include 本头持 FrameSaver 成员），故这两者的 inline
// 实现放在 FrameProcessor.h 末尾（ProcessTask 定义之后），避免循环 include。
// 本头只提供不依赖 ProcessTask 完整定义的实现。
// ============================================================

inline void FrameSaver::ensureDir(const QString &path) { QDir().mkpath(path); }

inline void FrameSaver::saveWindProfile(std::unique_ptr<const LidarToolkit::WindProfileResult> result,
                                        QString fileStem)
{
    if (!result || result->hSpeed.isEmpty())
        return;
    std::thread([result = std::move(result), stem = std::move(fileStem)]
                { doSaveWindProfile(*result, stem); })
        .detach();
}

// [独立线程] 风廓线快照落盘。
inline void FrameSaver::doSaveWindProfile(const LidarToolkit::WindProfileResult &result, const QString &fileStem)
{
    ensureDir("Windprofile");
    QFile file("Windprofile/" + fileStem + ".txt");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QTextStream ts(&file);
    auto writeArray = [&](const QVector<double> &vec)
    {
        ts << "[";
        for (int i = 0; i < vec.size(); ++i)
        {
            if (i > 0)
                ts << ",";
            ts << (std::isnan(vec[i]) ? "NaN" : QString::number(vec[i], 'f', 4));
        }
        ts << "]";
    };
    ts << "{\"HSpeed\":";
    writeArray(result.hSpeed);
    ts << ",\n";
    ts << "\"HDir\":";
    writeArray(result.hDir);
    ts << ",\n";
    ts << "\"VSpeed\":";
    writeArray(result.vSpeed);
    ts << ",\n";
    ts << "\"High\":";
    writeArray(result.high);
    ts << ",\n";
    ts << "\"Date\":\"" << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") << "\"\n}\n";
}
