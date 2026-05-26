#pragma once
#include <QObject>
#include "RunPlan.h"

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
    // TODO: 旧信号 angleReached/axisDataReady 已移除，需重新设计数据流
    // void onPTZArrived(PTZResult result);
    // void onAxisDataReady(DAQResult result);
    void onDeviceDisconnected();

private:
    void tryCalculateWindProfile(const QString &fileStem);

    PcapDevice &daq_;
    SerialDevice &ptz_;
    DataProcessor &processor_;
    const AppStatusBar &appStatus_;
    DataSaver *dataSaver_ = nullptr;
    // TODO: TokenBase 已模板化，currentToken_ 需重新设计类型
    // std::shared_ptr<TokenBase> currentToken_;
    QList<PLTStaticToolkit::WindProfileInput> homWindPoints_, cdlWindPoints_;
};
