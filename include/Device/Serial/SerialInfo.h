#pragma once
#include <libserialport.h>
#include <QList>
#include <QString>

// ============================================================
// SerialInfo.h — 串口设备信息 + 枚举 + 连接参数（轻量、独立于 Session/Handle/Device 栈）
//
// 单独拆出本文件的原因：SerialPortInfo + availablePorts() 是 UI 组合框
// （SerialPortListForComboBox）唯一需要的东西——UI 层不该为了拿一个数据结构和一个
// 枚举函数，被迫连带拖进 Session/Handle/Device 整套栈（对仗 PcapInfo.h 的取舍）。
// （原 Session::available() 枚举契约 2026-07-14 处决——枚举先于会话存在，唯一消费通路就是
// UI 组合框直调本文件自由函数；枚举职责归 Handle 属地待消费者。）SerialParams 同住
// （2026-07-07 随"处理器无状态化"
// 从 SerialDevice.h 迁入——当年理由是 Protocol<ParamT> 契约签名要认识它；处理器已亡，Pcap
// 侧参数已迁回 PcapDevice.h 各归宿主类之前[2026-07-14]。Serial 是同型族（原始即机器参数、
// Session/Handle 共用 ParamType），暂维持原位，随 Serial 政策入驻轮再定去留）。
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

// ------------------------------------------------------------
// SerialParams —— 云台串口连接参数（libserialport 词汇：裸 int + sp_parity）
//
// 持整个 SerialPortInfo（对仗 PcapHandleParams 持 NetworkInterfaceInfo）：枚举给出的设备
// 信息原样入参，身份比较由 info 自己定义（按 portName）。
// ------------------------------------------------------------
struct SerialParams
{
    SerialPortInfo portInfo;
    int baudRate = 9600;
    int dataBits = 8;
    int stopBits = 1; // libserialport 只收 1/2（无 1.5）
    sp_parity parity = SP_PARITY_NONE;

    bool operator==(const SerialParams &o) const
    {
        return portInfo == o.portInfo && baudRate == o.baudRate && dataBits == o.dataBits && stopBits == o.stopBits &&
               parity == o.parity;
    }

    bool operator!=(const SerialParams &o) const { return !operator==(o); }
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
