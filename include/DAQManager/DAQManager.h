#pragma once
#include <QObject>
#include "AppParamStore.h"

class DAQNPCapture;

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
    Q_OBJECT

public:
    explicit DAQManager(AppParamStore &params, QObject *parent = nullptr);

    ~DAQManager();

    // ── PTZ 角度转发（由 PTZManager 在实时角度更新时调用）────────
    void updatePTZAngles(double longitude, double latitude);

    // ── DAQ 设备连接 ──────────────────────────────────────────────
    bool connectToDevice();

    bool disconnectFromDevice();

    // ── 采集参数下发 ──────────────────────────────────────────────
    bool sendParamsToDevice();

    // ── 采集测试 ──────────────────────────────────────────────────
    // saveData：是否将数据写入磁盘（来自 AppWindow 的 chkDAQTestSave 状态）
    bool startTest(bool saveData);

    bool stopTest();

    // ── 正式采集（由 RUNManager 调用）─────────────────────────────
    bool startRun(bool isLoop, const QString &sessionDir = {});

    bool stopRun();

    bool isConnected() const;

signals:
    // 转发自 DAQNPCapture，供 PLTManager / RUNManager 订阅
    void oneFFTReceived(std::shared_ptr<const QByteArray> frame,
                        QString sessionDir,
                        QString fileStem,
                        QString timeStem,
                        double longitude,
                        double latitude);

    void testReceiveFinished(); // 单次测试采集完成
    void runReceiveFinished(); // 单次正式采集完成（Loop 模式每帧触发）
    void runAutoExit(); // 网络异常断开，通知 RUNManager 退出

private slots:
    void onReceiveFinished(); // 分发 testReceiveFinished / runReceiveFinished

private:
    enum class RunType { Stopped, Testing, Running };

    AppParamStore &params_;
    DAQNPCapture *capture_;
    RunType runType_ = RunType::Stopped;
};
