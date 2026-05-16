#pragma once
#include <QObject>
#include "PLTStaticToolkit.h"

struct RunPlan;
class DataProcessor;
class RUNManager;

// ============================================================
// DataSaver — 数据存储
//
// 连接 DataProcessor::axisDataReady 和 RUNManager::windProfileReady，
// 从 RunPlan 中读取所有数据写入磁盘。
// ============================================================
class DataSaver : public QObject {
    Q_OBJECT public:
    explicit DataSaver(DataProcessor &processor, RUNManager &runManager, QObject *parent = nullptr);

private slots:
    void onAxisDataReady(std::shared_ptr<RunPlan> plan);
    void onWindProfile(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
                       const QString &fileStem);

private:
    static void ensureDir(const QString &path);
    static QString buildDir(const QString &base, const RunPlan &plan);
    static QString buildFileStem(const QDateTime &specTime, double longitude, double latitude);
};
