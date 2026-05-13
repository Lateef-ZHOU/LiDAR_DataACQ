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

    /// 允许外部连接到 NPCapture 的 oneSpecReceived 信号，不暴露 DAQNPCapture 类型
    template<typename Func>
    QMetaObject::Connection connectToOneSpecReceived(QObject *receiver, Func slot) const {
        return connect(capture_, &DAQNPCapture::oneSPECReceived, receiver, slot);
    }

    // ── DAQ 设备连接 ──────────────────────────────────────────────
    [[nodiscard]] bool connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4,
                                       const int &hostPort, const quint32 &deviceIPv4, const int &devicePort) const;

    void disconnectFromDevice() const;

    // ── 采集参数下发 ──────────────────────────────────────────────
    [[nodiscard]] bool sendParamsToDevice(const int &gain, const int &maxValue, const int &durationSec) const;

    // ── 采集测试 ──────────────────────────────────────────────────
    // saveData：是否将数据写入磁盘（来自 AppWindow 的 chkDAQTestSave 状态）
    [[nodiscard]] bool startTestTRY() const;

    [[nodiscard]] bool startTest(const bool &isLoop, const bool &saveDataFlag, const int &durationSec,
                                 const QString &sessionName, const QDateTime &sessionTime, const double &longitude,
                                 const double &latitude);

    [[nodiscard]] bool stopTest();

    // ── 正式采集（由 RUNManager 调用）─────────────────────────────
    [[nodiscard]] bool startRunTRY() const;

    [[nodiscard]] bool startRun(const bool &isLoop, const bool &saveDataFlag, const int &durationSec,
                                const QString &sessionName, const QDateTime &sessionTime, const double &longitude,
                                const double &latitude);

    [[nodiscard]] bool stopRun();

signals:
    void currentTestFinished();

    void currentRunFinished();

    void testAutoStop();

    void runAutoStop();

private slots:
    void onReceiveFinished();

private:
    void allStop();

    enum class RunType {
        Stopped,
        Testing,
        Running
    };

    const AppStatusBar &appStatus_;
    DAQNPCapture *capture_;
    RunType runType_ = RunType::Stopped;
};
