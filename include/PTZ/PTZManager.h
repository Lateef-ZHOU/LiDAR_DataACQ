#pragma once
#include <QObject>
#include "AppStatusBar.h"
#include "PTZStaticToolkit.h"

class RunPlan;
class PTZDevice;

// ============================================================
// PTZManager — PTZ 云台流程编排
//
// 令牌互斥：tryLock(Token) / release(Token)。
// 包构造全部走 PTZStaticToolkit 静态方法。
// ============================================================
class PTZManager : public QObject {
    Q_OBJECT public:
    enum class Token { Idle, PTZAngleTest, PTZDirecTest, Run };

    explicit PTZManager(PTZDevice &device, const AppStatusBar &appStatus, QObject *parent = nullptr);
    ~PTZManager() override;

    [[nodiscard]] PTZDevice &device() const { return device_; }

    [[nodiscard]] bool tryLock(Token token);
    void release(Token token);
    bool startRun(Token token, std::shared_ptr<RunPlan> plan) const;
    void forceStop();
    [[nodiscard]] bool isLocked() const { return token_ != Token::Idle; }

    // ── 测试便捷方法 ────────────────────────────────────────
    bool startAngleTest(double longitude, double latitude);
    bool startDirecTest(PTZStaticToolkit::Direction direction, int hSpeed, int vSpeed);
    void stopTest();

signals:
    void runTargetArrived();

private:
    void targetArrivedSlot(std::shared_ptr<RunPlan> plan);

    PTZDevice &device_;
    const AppStatusBar &appStatus_;
    Token token_ = Token::Idle;
};
