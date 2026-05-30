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

    // ── Device 上抛回调 ────────────────────────────────────
    // Device 在构造时注入这两个静态函数，完成态 Result 由此进入 RUNManager。
    // 必须 static：AppWindow 成员初始化顺序里 Device 先于 RUNManager 构造，
    // 注入点拿不到 RUNManager 实例指针；况且 Device 也不应耦合 RUNManager 实例。
    //
    // TODO: 实现路由——按当前协程等待的目标分派到对应的 resume 点。
    //   现状是 stub，丢弃 result，编译先过；RUNManager 鉴权/路由层做完再补。
    static void onPTZResult(std::unique_ptr<PTZResult> result);
    static void onDAQResult(std::unique_ptr<DAQResult> result);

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
