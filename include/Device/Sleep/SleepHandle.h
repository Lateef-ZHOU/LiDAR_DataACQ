#pragma once
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Sleep/SleepSession.h" // SleepSession / SleepParams

// ============================================================
// SleepHandle — 薄句柄：HandleBase<SleepSession> + 虚信号（无状态栏装饰）
//
// 睡眠栈三件套（Session/Handle/Device）同住 Device/Sleep/，include 箭头单向向下：
//   SleepDevice → SleepHandle → SleepSession（+ 各自对应基类）。
// ============================================================
class SleepHandle : public HandleBase<SleepSession>
{
    Q_OBJECT

public:
    explicit SleepHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
    }

    ~SleepHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged(bool connected) override;
};
