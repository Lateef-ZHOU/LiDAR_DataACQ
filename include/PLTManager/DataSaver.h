#pragma once
#include "PLTStaticToolkit.h"
#include "RUNManager/RunPlan.h"

class DataProcessor;
class RUNManager;

// ============================================================
// DataSaver — 异步数据存储
//
// watch() 连接 DataProcessor::axisDataReady 信号，
// 收到 DAQResult 快照后异步写盘。
// ============================================================
class DataSaver : public QObject {
    Q_OBJECT public:
    explicit DataSaver(DataProcessor &processor, RUNManager &runManager, QObject *parent = nullptr);

    void watch(DAQResult result);

private slots:
    void onAxisDataReady(DAQResult result);
    void onWindProfile(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
                       const QString &fileStem);

private:
    static void ensureDir(const QString &path);
    static QString buildDir(const QString &base, const DAQResult &result);
    static QString buildFileStem(const QDateTime &specTime, double longitude, double latitude);
};
