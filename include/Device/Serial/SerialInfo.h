#pragma once
#include <libserialport.h>
#include <QList>
#include <QString>

// ============================================================
// SerialInfo.h — 串口设备信息 + 枚举（轻量、独立于 Session/Handle/Device 栈）
//
// 单独拆出本文件的原因：SerialPortInfo + availablePorts() 是 UI 组合框
// （SerialPortListForComboBox）唯一需要的东西——UI 层不该为了拿一个数据结构和一个
// 枚举函数，被迫连带拖进 Session/Handle/Device 整套栈（对仗 PcapInfo.h 的取舍）。
// SerialDevice.h 里的 SerialSession 也 include 本文件、把 availableDevices() 契约
// 转发到 SerialInfo::availablePorts()。
// ============================================================

// ------------------------------------------------------------
// SerialPortInfo —— 串口设备信息（对仗 Pcap 侧 NetworkInterfaceInfo：名字为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
struct SerialPortInfo
{
    QString portName;    // "COM3"——sp_get_port_by_name 的入参（身份键）
    QString description; // 设备描述（如 "USB-SERIAL CH340"）

    bool operator==(const SerialPortInfo &o) const { return portName == o.portName; }
    bool operator!=(const SerialPortInfo &o) const { return portName != o.portName; }
};

namespace SerialInfo
{
    // 设备枚举（对仗 PcapInfo::availableInterfaces）：sp_list_ports 列全部串口，
    // 逐个取 name + description 折进 info；列表用完即还（sp_free_port_list）。
    [[nodiscard]] inline QList<SerialPortInfo> availablePorts()
    {
        QList<SerialPortInfo> infos;
        sp_port **ports = nullptr;
        if (sp_list_ports(&ports) != SP_OK)
            return infos;
        for (int i = 0; ports[i] != nullptr; ++i)
        {
            infos.append({QString::fromLocal8Bit(sp_get_port_name(ports[i])),
                          QString::fromLocal8Bit(sp_get_port_description(ports[i]))});
        }
        sp_free_port_list(ports);
        return infos;
    }
}
