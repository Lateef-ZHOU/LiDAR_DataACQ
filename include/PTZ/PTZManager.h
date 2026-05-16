#pragma once
#include <memory>
#include "AppStatusBar.h"
#include "PTZPacketBuilder.h"

struct RunPlan;
class PTZConnection;
class PTZPacketReceiver;

// ============================================================
// PTZManager — PTZ 云台流程编排
//
// 通过引用接收 PTZConnection + PTZPacketBuilder + PTZPacketReceiver，
// 负责云台测试 / 正式运行的启停流程与状态管理。
// 通过 currentPlan_ 填写实际到达角度。
// ============================================================
class PTZManager : public QObject {
    Q_OBJECT public:
    explicit PTZManager(PTZConnection &connection, PTZPacketBuilder &builder,
                        PTZPacketReceiver &receiver, const AppStatusBar &appStatus,
                        QObject *parent = nullptr);
    ~PTZManager() override;

    [[nodiscard]] PTZConnection &connection() const { return connection_; }
    [[nodiscard]] PTZPacketBuilder &builder() const { return builder_; }
    [[nodiscard]] PTZPacketReceiver &receiver() const { return receiver_; }

    void setCurrentPlan(std::shared_ptr<RunPlan> plan);

signals:
    void testTargetArrived();
    void runTargetArrived();
    void testAutoStop();
    void runAutoStop();

private slots:
    void targetArrivedSlot(double longitude, double latitude);

public:
    // ── 统一 TRY ────────────────────────────────────────────────
    [[nodiscard]] bool startTRY() const;

    // ── 角度运转 ────────────────────────────────────────────────
    bool startAngle(const std::shared_ptr<RunPlan> &plan);
    bool startDirec(PTZPacketBuilder::Direction direction, int hSpeed, int vSpeed);
    bool stop();

private:
    void allStop();

    enum class RunType { Stopped, Testing, Running };

    PTZConnection &connection_;
    PTZPacketBuilder &builder_;
    PTZPacketReceiver &receiver_;
    const AppStatusBar &appStatus_;
    RunType runType_ = RunType::Stopped;
    std::shared_ptr<RunPlan> currentPlan_;
};
