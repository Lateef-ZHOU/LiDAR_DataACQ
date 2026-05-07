#pragma once
#include "AppStatusBar.h"
#include "DAQNPCapture.h"

// ============================================================
// DAQManager — DAQ 采集管理器
//
// V7 变化：
//   · 非单例，构造时接收 AppParamStore& 引用
//   · 移除 DAQAggregation（参数直接从 AppParamStore 读取）
//   · 移除 StatusBarManager（消息通过 params.statusBar 发送）
//   · 拥有 DAQNPCapture 对象的所有权
//   · 对外暴露 updatePTZAngles() 供 PTZManager 在角度更新时调用
//
// 生命周期：由 AppWindow 以值（或指针）方式持有，通过引用传递给其他模块。
// ============================================================
class DAQManager : public QObject {
    Q_OBJECT public:
    explicit DAQManager(const AppStatusBar &appStatus, QObject *parent = nullptr);

    ~DAQManager() override;

    // ── DAQ 设备连接 ──────────────────────────────────────────────
    [[nodiscard]] bool connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4,
                                       const quint16 &hostPort, const quint32 &deviceIPv4,
                                       const quint16 &devicePort) const;

    void disconnectFromDevice();

    // ── 采集参数下发 ──────────────────────────────────────────────
    [[nodiscard]] bool sendParamsToDevice(const quint16 &gain, const quint16 &maxValue,
                                          const quint16 &durationSec) const;

    // ── 采集测试 ──────────────────────────────────────────────────
    // saveData：是否将数据写入磁盘（来自 AppWindow 的 chkDAQTestSave 状态）
    [[nodiscard]] bool startTestTRY() const;

    bool startTest(const bool &isLoop, const bool &saveDataFlag, const int &durationSec, const QString &sessionName,
                   const QDateTime &sessionTime, const double &longitude, const double &latitude);

    bool stopTest();

    // ── 正式采集（由 RUNManager 调用）─────────────────────────────
    [[nodiscard]] bool startRunTRY() const;

    bool startRun(const bool &isLoop, const bool &saveDataFlag, const int &durationSec, const QString &sessionName,
                  const QDateTime &sessionTime, const double &longitude, const double &latitude);

    bool stopRun();

signals:
    void currentTestFinished(); // 单次正式测试完成（Loop 模式每帧触发）
    void currentRunFinished(); // 单次正式采集完成（Loop 模式每帧触发）
    void runAutoExit(); // 网络异常断开，通知 RUNManager 退出

private slots:
    void onReceiveFinished(); // 分发 testReceiveFinished / runReceiveFinished

private:
    enum class RunType {
        Stopped,
        Testing,
        Running
    };

    const AppStatusBar &appStatus_;
    DAQNPCapture *capture_;
    RunType runType_ = RunType::Stopped;
};
