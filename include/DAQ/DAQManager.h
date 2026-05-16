#pragma once
#include <memory>
#include "AppStatusBar.h"

struct RunPlan;
class DAQConnection;
class DAQPacketReceiver;

// ============================================================
// DAQManager — DAQ 采集流程编排
//
// 通过引用接收 DAQConnection + DAQPacketReceiver，
// 统一 start(plan) 处理测试与正式采集。
// ============================================================
class DAQManager : public QObject {
    Q_OBJECT public:
    explicit DAQManager(DAQConnection &connection, DAQPacketReceiver &receiver,
                        const AppStatusBar &appStatus, QObject *parent = nullptr);
    ~DAQManager() override;

    [[nodiscard]] bool startTRY() const;
    bool start(std::shared_ptr<RunPlan> plan);
    bool stop();

signals:
    void currentTestFinished();
    void currentRunFinished();
    void testAutoStop();
    void runAutoStop();

private slots:
    void onReceiveFinished();

private:
    void allStop();

    enum class RunType { Stopped, Testing, Running };

    DAQConnection &connection_;
    DAQPacketReceiver &receiver_;
    const AppStatusBar &appStatus_;
    RunType runType_ = RunType::Stopped;
};
