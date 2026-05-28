#pragma once
#include <QObject>
#include <QCoroTask>
#include "Device/Task.h"
#include "Device/DeviceBase.h"
#include "PLTManager/DataProcessor.h"
#include "PLTManager/DataSaver.h"
#include "Widgets/AppStatusBar.h"

class RUNManager : public QObject
{
    Q_OBJECT
public:
    explicit RUNManager(PcapDevice &daq, SerialDevice &ptz, DataProcessor &processor,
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
    void onDeviceDisconnected();

private:
    void tryCalculateWindProfile(const QString &fileStem);

    // ── 协程任务体 ─────────────────────────────────────
    // 单轴流程：转 PTZ → 等到位 → 启 DAQ → 等数据 → 返回
    // 当前为最小 demo，验证 Token + QCoro 链路；下一步接 DataProcessor
    QCoro::Task<bool> runFixedAxisCoro(double hAngle, double vAngle, int durationSec);

    PcapDevice &daq_;
    SerialDevice &ptz_;
    DataProcessor &processor_;
    const AppStatusBar &appStatus_;
    DataSaver *dataSaver_ = nullptr;
    QCoro::Task<bool> currentRun_;  // 必须持有，否则协程立即销毁
    QList<PLTStaticToolkit::WindProfileInput> homWindPoints_, cdlWindPoints_;
};
