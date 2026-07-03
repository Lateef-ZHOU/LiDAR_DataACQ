#pragma once
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Task/SleepTask.h"     // SleepTask / SleepResult
#include "Handle/SleepHandle.h" // SleepHandle（含 SleepParams；Session 已并入 Handle）

// ============================================================
// SleepDevice — 可取消的定时等待（伪设备，锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,T>（状态机） ← SleepDevice
// 句柄那套（SleepParams / SleepHandle，Session 已并入）在 Handle/SleepHandle.h，
// 任务/结果（SleepTask / SleepResult）在 Task/SleepTask.h，命令线格式在
// Task/SleepWire.h（命令归 Task 层）—— 跟真实设备一样的分层。
//
// 伪设备没有 UI 连接入口，构造即自连（永远 isOpen），这样协程随时能
// submitTask。其余（tryLock/releaseLock/cancel/submitTask、断联处理）
// 全部继承自 Device<SleepHandle, SleepTask>。
// ============================================================
class SleepDevice : public Device<SleepHandle, SleepTask>
{
    Q_OBJECT

public:
    explicit SleepDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent)
    {
        handle().connectToDevice(SleepParams{});  // 构造即自连
    }

    // 对称：构造自连 ↔ 析构断联。（~SleepHandle 也会兜底断，但显式更清楚，
    // 且此刻对象完整、handleConnChanged 仍落到本层。）
    ~SleepDevice() override { handle().disconnectFromDevice(); }

private:
    // 设备级中止命令：撤表（finishRun(nullptr) 发它把 worker 的 QTimer 停掉）。
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override
    {
        return {SleepWire::encodeMs(SleepWire::kDisarm)};
    }
};
