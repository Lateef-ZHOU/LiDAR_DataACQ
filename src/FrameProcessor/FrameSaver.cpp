#include "DataSaver.h"
#include <QDir>
#include <QFile>
#include <QTextStream>
#include "PLTManager/DataProcessor.h"

DataSaver::DataSaver(DataProcessor &processor, QObject *parent)
    : QObject(parent)
{
    // TODO: AxisDataBundle 为 move-only 类型，跨线程信号需改为 shared_ptr
    Q_UNUSED(processor);
    // connect(&processor, &DataProcessor::axisDataReady, this, &DataSaver::onAxisDataReady);
}

void DataSaver::watch(AxisDataBundle) {}

// ── 路径工具 ────────────────────────────────────────────────
void DataSaver::ensureDir(const QString &path) { QDir().mkpath(path); }
QString DataSaver::buildDir(const QString &base, const AxisDataBundle &result)
{
    return base + "/" + result.dateStr() + "/" + result.timeStr() + "_" + result.sessionName;
}
QString DataSaver::buildFileStem(const QDateTime &specTime, const double longitude, const double latitude)
{
    return specTime.toString("HHmmss_zzz") + "_" +
           QString::number(longitude, 'f', 2) + "_" + QString::number(latitude, 'f', 2);
}

// ── 轴数据到齐 → 保存 ─────────────────────────────────────
void DataSaver::onAxisDataReady(std::shared_ptr<AxisDataBundle> result)
{
    if (!result || result->sessionName.isEmpty())
        return;
    if (!result->dataReady())
        return;

    const QString dir = buildDir("Rawdata", *result);
    const QString stem = buildFileStem(result->dataTime, *result->actualLongitude, *result->actualLatitude);
    ensureDir(dir);

    QFile rawFile(dir + "/" + stem + ".bin");
    if (rawFile.open(QIODevice::WriteOnly) && result->rawFrame)
        rawFile.write(result->rawFrame->constData(), result->rawFrame->size());

    const QString specDir = buildDir("Rawspec", *result);
    ensureDir(specDir);
    QFile homFile(specDir + "/HOM_" + result->dataTime.toString("HHmmss_zzz") + ".bin");
    if (homFile.open(QIODevice::WriteOnly) && result->homSpec)
        homFile.write(reinterpret_cast<const char *>(result->homSpec->GetPointer(0)),
                      result->homSpec->GetNumberOfTuples() * sizeof(quint64));
    QFile cdlFile(specDir + "/CDL_" + result->dataTime.toString("HHmmss_zzz") + ".bin");
    if (cdlFile.open(QIODevice::WriteOnly) && result->cdlSpec)
        cdlFile.write(reinterpret_cast<const char *>(result->cdlSpec->GetPointer(0)),
                      result->cdlSpec->GetNumberOfTuples() * sizeof(quint64));

    const QString radDir = buildDir("Radialwind", *result);
    ensureDir(radDir);
    QFile radFile(radDir + "/" + stem + ".txt");
    if (radFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        QTextStream ts(&radFile);
        auto writeArray = [&](const QVector<double> &vec)
        {
            ts << "[";
            for (int i = 0; i < vec.size(); ++i)
            {
                if (i > 0)
                    ts << ",";
                ts << (std::isnan(vec[i]) ? "NaN" : QString::number(vec[i], 'f', 6));
            }
            ts << "]";
        };
        ts << "{\n  \"Vrcdl\":";
        writeArray(*result->cdlWS);
        ts << ",\n";
        ts << "  \"CNRcdl\":";
        writeArray(*result->cdlCNR);
        ts << ",\n";
        ts << "  \"Vrhom\":";
        writeArray(*result->homWS);
        ts << ",\n";
        ts << "  \"CNRhom\":";
        writeArray(*result->homCNR);
        ts << ",\n";
        ts << "  \"date\":\"" << result->dataTime.toString("yyyy-MM-dd HH:mm:ss") << "\"\n}\n";
    }
}

// ── 风廓线 ──────────────────────────────────────────────────
void DataSaver::onWindProfile(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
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
