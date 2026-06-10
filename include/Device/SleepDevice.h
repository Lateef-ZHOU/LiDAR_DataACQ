#pragma once
#include "Device/DeviceBase.h"  // DeviceManager / DeviceBase / DeviceLock
#include "Task/SleepTask.h"     // SleepTask / SleepResult
#include "Handle/SleepHandle.h" // SleepHandle（含 SleepSession / SleepParams）

// ============================================================
// SleepDevice — 可取消的定时等待（伪设备，锁层 + 状态机）
//
//   DeviceBase（状态机） ← DeviceManager（锁层） ← SleepDevice
// 句柄那套（SleepParams / SleepSession / SleepHandle）在 Handle/SleepHandle.h，
// 任务/结果（SleepTask / SleepResult）在 Task/SleepTask.h，命令线格式在
// Protocol/SleepWire.h —— 跟真实设备一样的分层。
//
// 伪设备没有 UI 连接入口，构造即自连（永远 isOpen），这样协程随时能
// submitTask。其余（tryLock/releaseLock/cancel/submitTask、断联 override）
// 全部继承自 DeviceManager<SleepHandle, SleepTask>。
// ============================================================
class SleepDevice : public DeviceManager<SleepHandle, SleepTask>
{
    Q_OBJECT

public:
    explicit SleepDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceManager(statusBar, parent)
    {
        handle().connectToDevice(SleepParams{});  // 构造即自连
    }

    // 对称：构造自连 ↔ 析构断联。（~SleepHandle 也会兜底断，但显式更清楚，
    // 且此刻对象完整、handleConnChanged 虚分派仍落到正确的 override。）
    ~SleepDevice() override { handle().disconnectFromDevice(); }
};
