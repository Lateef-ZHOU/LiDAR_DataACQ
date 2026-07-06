#pragma once
#include <memory>
#include "Device/Pcap/PcapDevice.h" // 族根 PcapDevice（Device<PcapHandle, PcapTask> + 虚工厂契约）
#include "Device/Pcap/hfnlDAQ/HfnlTask.h" // 本卡任务（型号耦合止于本文件）

// ============================================================
// HfnlDevice — 国实采集卡设备子类（B 方案继承延伸：一台 Device 一种 Task）
//
// 族根 PcapDevice 携带全部机制（锁骨架 / 状态机 / submitTask / 断联取消），本类只补型号
// 虚工厂——上层（RUNManager / HfnlDAQ 模块）持 PcapDevice& 调 makeAcqTask，拿到的即
// HfnlTask（p0/p1 启动 + allSpecByte 判齐）。加国耀 = 平行新增 LidarQDevice（常发流无命令
// + 帧重组判齐），两实例可同连（BPF 过滤器护栏要求端口/设备 IP 至少一处不同）。
// ============================================================
class HfnlDevice final : public PcapDevice
{
    Q_OBJECT

public:
    using PcapDevice::PcapDevice;

    [[nodiscard]] std::shared_ptr<PcapTask> makeAcqTask(const int durationSec) const override
    {
        return std::make_shared<HfnlTask>(durationSec);
    }
};
