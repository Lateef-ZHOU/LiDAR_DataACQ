#pragma once
#include <QList>
#include <QObject>
#include "PLTStaticToolkit.h"
#include "RunPlan.h"

class DAQManager;
class PTZManager;
class DataProcessor;
class AppStatusBar;

Q_DECLARE_METATYPE(std::shared_ptr<RunPlan>)

// ============================================================
// RUNManager — 采集运行状态机
//
// 通过 shared_ptr<RunPlan> 在 PTZ / DAQ / DataProcessor 间"踢皮球"。
// 非单例，由 AppWindow 持有。
// ============================================================
class RUNManager : public QObject {
    Q_OBJECT public:
    explicit RUNManager(DAQManager &daq, PTZManager &ptz, DataProcessor &processor,
                        const AppStatusBar &appStatus, QObject *parent = nullptr);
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
    void onDAQFinished();
    void onAxisDataReady(std::shared_ptr<RunPlan> plan);

private:
    void allStop();
    void tryCalculateWindProfile(std::shared_ptr<RunPlan> plan);
    bool goToNextAxis();
    void kickToDAQ() const;

    DAQManager &daq_;
    PTZManager &ptz_;
    DataProcessor &processor_;
    const AppStatusBar &appStatus_;

    bool running_ = false;
    std::shared_ptr<RunPlan> currentPlan_;
};
