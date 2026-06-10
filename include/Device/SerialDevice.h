#pragma once
#include <QByteArray>
#include "Device/DeviceBase.h"   // DeviceManager / DeviceBase / DeviceLock
#include "Task/PTZTask.h"        // PTZTask / PTZResult
#include "Handle/SerialHandle.h" // SerialHandle（含 SerialSession / PTZParams）
#include "Protocol/PelcoD.h"

// ============================================================
// SerialDevice — 串口 / 云台（锁层 + 状态机）
//
//   DeviceBase（状态机） ← DeviceManager（锁层） ← SerialDevice
// 句柄那套（PTZParams / SerialSession / SerialHandle）在 Handle/SerialHandle.h。
// ============================================================
class SerialDevice : public DeviceManager<SerialHandle, PTZTask>
{
    Q_OBJECT

public:
    using DeviceManager::DeviceManager;

    // ── PTZ 非 Plan 类指令（preset / 查询）────────────────
    // 业务上由 AppWindow 透过 rawSend 直接发，不走 startRun 状态机
    [[nodiscard]] static QByteArray buildPresetting(const quint8 preset, const bool setFlag)
    {
        return PelcoD::makeFrame(setFlag ? 0x03 : 0x07, 0x00, preset, 0);
    }
    [[nodiscard]] static QByteArray buildQueryLongitude()
    {
        return PelcoD::makeFrame(0x51, 0x00, 0x00, 0x52);
    }
    [[nodiscard]] static QByteArray buildQueryLatitude()
    {
        return PelcoD::makeFrame(0x53, 0x00, 0x00, 0x54);
    }

private:
    // [worker] 实时状态栏更新——独立于 Plan 流程，每包都跑
    // AppStatusBar 的 setter 是 signal，自动 hop 到主线程，跨线程安全
    // 字节解析委托给 PTZResult 静态方法，Device 不持有任何布局知识
    void onDataReceived(const QByteArray &raw) override
    {
        if (!PTZResult::hasCurrent(raw))
            return;
        statusBar_.setPTZReceiveStatus(PTZResult::curLon(raw), PTZResult::curLat(raw));
    }
};
