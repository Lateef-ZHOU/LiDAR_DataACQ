#pragma once
#include <QObject>
#include "PLTStaticToolkit.h"

struct RunPlan;
class DataProcessor;
class RUNManager;

// ============================================================
// DataSaver — 异步数据存储
//
// watch(plan) 连接 DataProcessor::axisDataReady 信号，
// 收到 shared_ptr<RunPlan> snapshot 后异步写盘。
// ============================================================
class DataSaver : public QObject {
    Q_OBJECT public:
    explicit DataSaver(DataProcessor &processor, RUNManager &runManager, QObject *parent = nullptr);

    void watch(std::shared_ptr<RunPlan> plan);

private slots:
    void onAxisDataReady(std::shared_ptr<RunPlan> plan);
    void onWindProfile(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
                       const QString &fileStem);

private:
    static void ensureDir(const QString &path);
    static QString buildDir(const QString &base, const RunPlan &plan);
    static QString buildFileStem(const QDateTime &specTime, double longitude, double latitude);
};
