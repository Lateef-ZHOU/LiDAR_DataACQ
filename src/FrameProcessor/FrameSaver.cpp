#include "FrameSaver.h"
#include <QDir>
#include <QFile>
#include <QTextStream>
#include "FrameProcessor/FrameProcessor.h"

void FrameSaver::ensureDir(const QString &path) { QDir().mkpath(path); }

// [Processor 的 worker 线程同步] task->save 决定要不要存。
void FrameSaver::save(const std::shared_ptr<const ProcessTask> &task)
{
    if (!task || !task->save)
        return;
    // TODO: 按 task->submitterTag / sessionTime / frameTime 编排目录与文件名，
    //       写 *task->rawFrame / *task->homSpec / *task->cdlSpec /
    //       *task->homWS / *task->cdlWS / *task->homCNR / *task->cdlCNR /
    //       *task->longitude / *task->latitude。
}

// [Processor 的 worker 线程同步] 风廓线快照落盘。
void FrameSaver::onWindProfile(const std::unique_ptr<const LidarToolkit::WindProfileResult> &result,
                               const QString &fileStem)
{
    if (!result || result->hSpeed.isEmpty())
        return;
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
    writeArray(result->hSpeed);
    ts << ",\n";
    ts << "\"HDir\":";
    writeArray(result->hDir);
    ts << ",\n";
    ts << "\"VSpeed\":";
    writeArray(result->vSpeed);
    ts << ",\n";
    ts << "\"High\":";
    writeArray(result->high);
    ts << ",\n";
    ts << "\"Date\":\"" << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") << "\"\n}\n";
}
