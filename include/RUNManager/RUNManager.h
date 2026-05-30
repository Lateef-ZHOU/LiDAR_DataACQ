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
    ~RUNManager() override;

    bool startFixedAxis(double hAngle, double vAngle, int durationSec);
    void stopFixedAxis();
    bool startManualFourAxis(double h1, double h2, double h3, double h4, double vAngle, int durationSec);
    void stopManualFourAxis();
    bool startOffsetFourAxis(double offset, double vAngle, int durationSec);
    void stopOffsetFourAxis();

    // ── Device 上抛回调 ────────────────────────────────────
    // Device 在构造时注入 (static fn, this) 二元组，运行时通过 user 拿回 RUNManager
    // 实例 —— 与 HandleBase::DataCallback 同形（pcap_loop 那套 user 指针风格）。
    // 不再依赖单例，理论上可共存多个 RUNManager。
    //
    // AppWindow 成员初始化顺序里 Device 先于 RUNManager，但 &runManager_ 在 brace
    // init 求值时只是个地址表达式，不要求 runManager_ 已构造；回调实际触发已经
    // 在 AppWindow ctor 结束之后，那时 runManager_ 早已就位。
    //
    // onDAQResult: 取字节 → QueuedConnection 投到 DataProcessor 线程（Qt 规定
    //              图表必须主线程，DataProcessor 在自己的 QThread 里跑算力活，
    //              算完再各自 signal 出去找 chart / DataSaver，RUNManager 不
    //              直接经手这两个下游）。
    // onPTZResult: TODO 路由到当前协程的 resume 点（鉴权/路由层补）。
    static void onPTZResult(void *user, std::unique_ptr<PTZResult> result);
    static void onDAQResult(void *user, std::unique_ptr<DAQResult> result);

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
    QCoro::Task<bool> currentRun_;  // 必须持有，否则协程立即销毁
    QList<PLTStaticToolkit::WindProfileInput> homWindPoints_, cdlWindPoints_;
};
