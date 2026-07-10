#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QString>
#include <QtGlobal>

// Windows 网卡枚举（顺序敏感）
// clang-format off  --  顺序敏感：WinSock2.h 必须在 Windows.h 之前
#include <WinSock2.h>
 // ReSharper disable once CppWrongIncludesOrder
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
// clang-format on

// ============================================================
// PcapInfo.h — 数采网卡设备信息 + 枚举 + 连接参数（轻量、独立于 Session/Handle/Device 栈）
//
// 单独拆出本文件的原因：NetworkInterfaceInfo + availableInterfaces() 是 UI 组合框
// （NetworkInterfaceListForComboBox）唯一需要的东西——UI 层不该为了拿一个数据结构和一个
// 枚举函数，被迫连带拖进 Session/Handle/Device 整套栈（那意味着连带 PcapCollector.h、
// Device/DeviceBase.h 的 QThread/协程相关重量级依赖）。PcapDevice.h 里的 PcapSession
// 也 include 本文件、把 availableDevices() 契约转发到 PcapInfo::availableInterfaces()。
// PcapParams 同住（2026-07-07 随"处理器无状态化"从 PcapDevice.h 迁入）：参数内嵌 Info、
// 同属连接前知识（UI 填 → Session 持 → 协议按次借），且 PcapProtocol 的 feed/wrap 签名
// 要认识它——住 Device.h 会环。
// ============================================================

// ------------------------------------------------------------
// NetworkInterfaceInfo —— 网卡设备信息（pcapDeviceName 为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
struct NetworkInterfaceInfo
{
    QString friendlyName;
    QString description;
    QString pcapDeviceName;
    QByteArray macAddress;

    bool operator==(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName == ifaceInfo.pcapDeviceName; }
    bool operator!=(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName != ifaceInfo.pcapDeviceName; };
};

// ------------------------------------------------------------
// PcapParams —— 数采连接参数（UI 填、Session 构造期持有、协议封帧/应答按次借）
// ------------------------------------------------------------
struct PcapParams
{
    NetworkInterfaceInfo ifaceInfo;
    quint32 hostIPv4 = 0;
    quint16 hostPort = 0;
    QByteArray deviceMAC; // 设备 MAC（6 字节，UI 配置——对端 MAC 是配置知识，不靠 RX 学）
    quint32 deviceIPv4 = 0;
    quint16 devicePort = 0;

    bool operator==(const PcapParams &o) const
    {
        return ifaceInfo == o.ifaceInfo && hostIPv4 == o.hostIPv4 && hostPort == o.hostPort && deviceMAC == o.deviceMAC && deviceIPv4 == o.deviceIPv4 && devicePort == o.devicePort;
    }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }
};

namespace PcapInfo
{
    // 设备枚举：GetAdaptersAddresses 列网卡，仅收以太网/Wi-Fi（Npcap managed mode 下两者帧格式
    // 统一为伪以太网帧）且 MAC 六字节者。
    [[nodiscard]] inline QList<NetworkInterfaceInfo> availableInterfaces()
    {
        QList<NetworkInterfaceInfo> infos;
        ULONG bufferSize = 0;
        if (GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, nullptr, &bufferSize) != ERROR_BUFFER_OVERFLOW)
            return infos;
        for (;;)
        {
            const std::unique_ptr<BYTE[]> buffer(new BYTE[bufferSize]);
            auto *allAdapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.get());
            const ULONG result = GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, allAdapters, &bufferSize);
            if (result == ERROR_NO_DATA)
                return infos;
            if (result == ERROR_BUFFER_OVERFLOW)
                continue;
            if (result != NO_ERROR)
                return infos;
            for (const auto *adapter = allAdapters; adapter != nullptr; adapter = adapter->Next)
            {
                if (adapter->IfType != IF_TYPE_ETHERNET_CSMACD && adapter->IfType != IF_TYPE_IEEE80211)
                    continue;
                if (adapter->PhysicalAddressLength != 6)
                    continue;
                NetworkInterfaceInfo info;
                info.friendlyName = QString::fromWCharArray(adapter->FriendlyName);
                info.description = QString::fromWCharArray(adapter->Description);
                info.pcapDeviceName = QStringLiteral("\\Device\\NPF_") + QString::fromLatin1(adapter->AdapterName);
                info.macAddress = QByteArray(reinterpret_cast<const char *>(adapter->PhysicalAddress), 6);
                infos.append(info);
            }
            break;
        }
        return infos;
    }
}
