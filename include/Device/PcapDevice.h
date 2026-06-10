#pragma once
#include <QByteArray>
#include "Device/DeviceBase.h" // DeviceManager / DeviceBase / DeviceLock
#include "Task/DAQTask.h"      // DAQTask / DAQResult
#include "Handle/PcapHandle.h" // PcapHandle（含 PcapSession / DAQParams）

// ============================================================
// PcapDevice — 数采（锁层 + 状态机）
//
//   DeviceBase（状态机） ← DeviceManager（锁层） ← PcapDevice
// 句柄那套（DAQParams / PcapSession / PcapHandle）在 Handle/PcapHandle.h。
// ============================================================
class PcapDevice : public DeviceManager<PcapHandle, DAQTask>
{
    Q_OBJECT
    // 注：Q_OBJECT 保留是为 QObject 元对象机制（parent-child / 跨线程 invokeMethod）。
    // 当前没有自定义 signals/slots——result 走 task.cb 闪现，断联走 Handle 的 Qt signal。
public:
    using DeviceManager::DeviceManager;

    [[nodiscard]] static QByteArray buildParamsGain(const quint16 gain)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x02));
        p.append(static_cast<char>(gain >> 8 & 0xFF));
        p.append(static_cast<char>(gain & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsMaxValue(const quint16 maxValue)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x03));
        p.append(static_cast<char>(maxValue >> 8 & 0xFF));
        p.append(static_cast<char>(maxValue & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsDuration(const quint16 durationSec)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x04));
        p.append(static_cast<char>(durationSec >> 8 & 0xFF));
        p.append(static_cast<char>(durationSec & 0xFF));
        return p;
    }
};
