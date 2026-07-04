#pragma once
#include <QByteArray>
#include "Device/DeviceBase.h" // DeviceBase / Device / DeviceLock
#include "Task/DAQTask.h"      // DAQTask / DAQResult
#include "Device/Pcap/PcapHandle.h" // PcapHandle（栈内下层，同夹）

// ============================================================
// PcapDevice — 数采（锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,T>（状态机） ← PcapDevice
// 栈内下层（NetworkInterfaceInfo / DAQParams / PcapSession / PcapHandle）同住 Device/Pcap/。
// 本层对 UI 零认知：按钮接线由 AppWindow（上层）经 handle() 完成。
// ============================================================
class PcapDevice : public Device<PcapHandle, DAQTask>
{
    Q_OBJECT
    // 注：Q_OBJECT 保留是为 QObject 元对象机制（parent-child / 跨线程 invokeMethod）。
    // 当前没有自定义 signals/slots——result 走 Task 数据通道，断联走 Handle 的 Qt signal。
public:
    using Device::Device;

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
