#include "DataSaver.h"
#include <QDir>
#include <QFile>
#include <QTextStream>
#include "PLTManager/DataProcessor.h"
#include "RUNManager/RunPlan.h"
#include "RUNManager/RUNManager.h"

DataSaver::DataSaver(DataProcessor &processor, RUNManager &runManager, QObject *parent)
    : QObject(parent) {
    connect(&processor, &DataProcessor::axisDataReady, this, &DataSaver::onAxisDataReady);
    connect(&runManager, &RUNManager::windProfileReady, this, &DataSaver::onWindProfile);
}

void DataSaver::watch(std::shared_ptr<RunPlan>) {}

// ── 路径工具 ────────────────────────────────────────────────
void DataSaver::ensureDir(const QString &path) { QDir().mkpath(path); }
QString DataSaver::buildDir(const QString &base, const RunPlan &plan) {
    return base + "/" + plan.dateStr() + "/" + plan.timeStr() + "_" + plan.sessionName;
}
QString DataSaver::buildFileStem(const QDateTime &specTime, const double longitude, const double latitude) {
    return specTime.toString("HHmmss_zzz") + "_" +
           QString::number(longitude, 'f', 2) + "_" + QString::number(latitude, 'f', 2);
}

// ── 轴数据到齐 → 保存 ─────────────────────────────────────
void DataSaver::onAxisDataReady() {
    auto *plan = qobject_cast<RunPlan *>(sender());
    if (!plan || plan->sessionName.isEmpty()) return;
    const auto &ax = plan->current();
    if (!ax.daq.dataReady()) return;

    const QString dir = buildDir("Rawdata", *plan);
    const QString stem = buildFileStem(ax.daq.dataTime, ax.ptz.actualLongitude, ax.ptz.actualLatitude);
    ensureDir(dir);

    QFile rawFile(dir + "/" + stem + ".bin");
    if (rawFile.open(QIODevice::WriteOnly) && ax.daq.rawFrame)
        rawFile.write(ax.daq.rawFrame->constData(), ax.daq.rawFrame->size());

    const QString specDir = buildDir("Rawspec", *plan);
    ensureDir(specDir);
    QFile homFile(specDir + "/HOM_" + ax.daq.dataTime.toString("HHmmss_zzz") + ".bin");
    if (homFile.open(QIODevice::WriteOnly) && ax.daq.homSpec)
        homFile.write(reinterpret_cast<const char *>(ax.daq.homSpec->GetPointer(0)),
                      ax.daq.homSpec->GetNumberOfTuples() * sizeof(quint64));
    QFile cdlFile(specDir + "/CDL_" + ax.daq.dataTime.toString("HHmmss_zzz") + ".bin");
    if (cdlFile.open(QIODevice::WriteOnly) && ax.daq.cdlSpec)
        cdlFile.write(reinterpret_cast<const char *>(ax.daq.cdlSpec->GetPointer(0)),
                      ax.daq.cdlSpec->GetNumberOfTuples() * sizeof(quint64));

    const QString radDir = buildDir("Radialwind", *plan);
    ensureDir(radDir);
    QFile radFile(radDir + "/" + stem + ".txt");
    if (radFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&radFile);
        auto writeArray = [&](const QVector<double> &vec) {
            ts << "[";
            for (int i = 0; i < vec.size(); ++i) {
                if (i > 0) ts << ",";
                ts << (std::isnan(vec[i]) ? "NaN" : QString::number(vec[i], 'f', 6));
            }
            ts << "]";
        };
        ts << "{\n  \"Vrcdl\":";  writeArray(*ax.daq.cdlWS); ts << ",\n";
        ts << "  \"CNRcdl\":"; writeArray(*ax.daq.cdlCNR); ts << ",\n";
        ts << "  \"Vrhom\":";  writeArray(*ax.daq.homWS); ts << ",\n";
        ts << "  \"CNRhom\":"; writeArray(*ax.daq.homCNR); ts << ",\n";
        ts << "  \"date\":\"" << ax.daq.dataTime.toString("yyyy-MM-dd HH:mm:ss") << "\"\n}\n";
    }
}

// ── 风廓线 ──────────────────────────────────────────────────
void DataSaver::onWindProfile(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
                              const QString &fileStem) {
    if (!result || result->hSpeed.isEmpty()) return;
    ensureDir("Windprofile");
    QFile file("Windprofile/" + fileStem + ".txt");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream ts(&file);
    auto writeArray = [&](const QVector<double> &vec) {
        ts << "[";
        for (int i = 0; i < vec.size(); ++i) {
            if (i > 0) ts << ",";
            ts << (std::isnan(vec[i]) ? "NaN" : QString::number(vec[i], 'f', 4));
        }
        ts << "]";
    };
    ts << "{\"HSpeed\":";  writeArray(result->hSpeed); ts << ",\n";
    ts << "\"HDir\":";     writeArray(result->hDir);   ts << ",\n";
    ts << "\"VSpeed\":";   writeArray(result->vSpeed); ts << ",\n";
    ts << "\"High\":";     writeArray(result->high);   ts << ",\n";
    ts << "\"Date\":\"" << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") << "\"\n}\n";
}
