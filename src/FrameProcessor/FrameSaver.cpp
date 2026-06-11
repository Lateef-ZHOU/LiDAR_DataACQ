#include "FrameSaver.h"
#include <cmath>
#include <thread>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include "FrameProcessor/FrameProcessor.h"

void FrameSaver::ensureDir(const QString &path) { QDir().mkpath(path); }

// 异步：起 detached 线程跑 doSave 立即返回。task 按值 move 进 lambda，
// shared_ptr 保活数据（含 vtk / QVector 等）到线程结束。
void FrameSaver::save(std::shared_ptr<const ProcessTask> task)
{
    if (!task || !task->save)
        return;
    std::thread([task = std::move(task)] { doSave(*task); }).detach();
}

void FrameSaver::saveWindProfile(std::unique_ptr<const LidarToolkit::WindProfileResult> result,
                                 QString fileStem)
{
    if (!result || result->hSpeed.isEmpty())
        return;
    std::thread([result = std::move(result), stem = std::move(fileStem)]
                { doSaveWindProfile(*result, stem); })
        .detach();
}

// [独立线程] 单帧落盘。
void FrameSaver::doSave(const ProcessTask &task)
{
    // TODO: 按 task.submitterTag / sessionTime / frameTime 编排目录与文件名，
    //       写 *task.rawFrame / *task.homSpec / *task.cdlSpec /
    //       *task.homWS / *task.cdlWS / *task.homCNR / *task.cdlCNR /
    //       task.longitude / task.latitude。
    (void)task;
}

// [独立线程] 风廓线快照落盘。
void FrameSaver::doSaveWindProfile(const LidarToolkit::WindProfileResult &result, const QString &fileStem)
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
