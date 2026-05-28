#pragma once
#include "PLTStaticToolkit.h"
#include "PLTManager/AxisDataBundle.h"
#include "PLTManager/DataProcessor.h"

// ============================================================
// DataSaver — 异步数据存储
//
// 构造函数连接 DataProcessor::axisDataReady 信号，
// 收到 AxisDataBundle 快照后异步写盘。
// windProfileReady → onWindProfile 连接由外部完成。
// ============================================================
class DataSaver : public QObject
{
Q_OBJECT public : explicit DataSaver(DataProcessor &processor, QObject *parent = nullptr);

    void watch(AxisDataBundle result);

public slots:
    void onAxisDataReady(std::shared_ptr<AxisDataBundle> result);
    void onWindProfile(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
                       const QString &fileStem);

private:
    static void ensureDir(const QString &path);
    static QString buildDir(const QString &base, const AxisDataBundle &result);
    static QString buildFileStem(const QDateTime &specTime, double longitude, double latitude);
};
