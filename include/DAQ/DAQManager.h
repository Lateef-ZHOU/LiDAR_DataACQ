#pragma once
#include <memory>
#include <QObject>
#include "AppStatusBar.h"

struct RunPlan;
class DAQDevice;

// ============================================================
// DAQManager — DAQ 采集流程编排
//
// 持有 DAQDevice&，通过令牌 tryLock/release 互斥。
// RunPlan 纯参数，贯穿 start → receive → oneSPECReceived。
// ============================================================
class DAQManager : public QObject {
    Q_OBJECT public:
    enum class Token { Idle, DAQTest, Run };

    explicit DAQManager(DAQDevice &device, const AppStatusBar &appStatus, QObject *parent = nullptr);
    ~DAQManager() override;

    [[nodiscard]] bool tryLock(Token token);
    void release(Token token);
    bool start(Token token, const std::shared_ptr<RunPlan> &plan) const;
    void forceStop();
    [[nodiscard]] bool isLocked() const { return token_ != Token::Idle; }

    // ── 测试便捷方法 ────────────────────────────────────────
    bool startTest(bool saveData, int durationSec, double longitude, double latitude);
    void stopTest();

private:
    DAQDevice &device_;
    const AppStatusBar &appStatus_;
    Token token_ = Token::Idle;
};
