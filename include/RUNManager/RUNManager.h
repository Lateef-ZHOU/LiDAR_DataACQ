#pragma once
#include <QObject>
#include "RunPlan.h"

class DAQManager;
class PTZManager;
class DataProcessor;
class AppStatusBar;

// ============================================================
// RUNManager — 采集运行状态机
//
// 创建 RunPlan，注册到 DAQ + PTZ，连接 axisDataReady，
// plan 销毁时自动释放所有设备锁。
// ============================================================
class DataSaver;

class RUNManager : public QObject {
    Q_OBJECT public:
    explicit RUNManager(DAQManager &daq, PTZManager &ptz, DataProcessor &processor,
                        const AppStatusBar &appStatus, QObject *parent = nullptr);
    void setDataSaver(DataSaver *saver);
    ~RUNManager() override;

    bool startFixedAxis(double hAngle, double vAngle, int durationSec);
    void stopFixedAxis();
    bool startManualFourAxis(double h1, double h2, double h3, double h4, double vAngle, int durationSec);
    void stopManualFourAxis();
    bool startOffsetFourAxis(double offset, double vAngle, int durationSec);
    void stopOffsetFourAxis();

signals:
    void windProfileReady(std::shared_ptr<const PLTStaticToolkit::WindProfileResult> result,
                          const QString &fileStem);

private slots:
    void onPTZArrived();
    void onAxisDataReady(const std::shared_ptr<RunPlan> &plan);

private:
    void tryCalculateWindProfile();

    DAQManager &daq_;
    PTZManager &ptz_;
    DataProcessor &processor_;
    const AppStatusBar &appStatus_;
    DataSaver *dataSaver_ = nullptr;
    std::shared_ptr<RunPlan> currentPlan_;
    QList<PLTStaticToolkit::WindProfileInput> homWindPoints_, cdlWindPoints_;
};
