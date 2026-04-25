#pragma once
#include <QByteArray>

// ============================================================
// DAQStaticToolkit — 纯静态网络包构造工具
//
// V7 变化：
//   · 移除 InterfaceInfo / GetAllInterfaceInfo（已由 NetworkInterfaceListForComboBox 承担）
//   · 移除 MACString2ByteArray / MACByteArray2String / String2HostAddress
//     （已由 MACParamForLineEdit / IPv4ParamForLineEdit 承担）
//   · 移除对 StatusBarManager 的依赖
//   · Windows 系统头全部收入 .cpp，本头文件无平台依赖
// ============================================================
class DAQStaticToolkit {
public:
    DAQStaticToolkit() = delete;

    ~DAQStaticToolkit() = delete;

    // ── 以太网帧构建 ─────────────────────────────────────────────
    // 构建完整的 Ethernet II / IPv4 / UDP 帧（含 IP 与 UDP 校验和）
    static QByteArray BuildUDPPacket(const QByteArray &srcMAC,
                                     const QByteArray &dstMAC,
                                     const QHostAddress &srcIP,
                                     const QHostAddress &dstIP,
                                     quint16 srcPort,
                                     quint16 dstPort,
                                     const QByteArray &payload);

    // 构建 ARP 应答帧（操作码 = 2）
    static QByteArray BuildARPPacket(const QByteArray &srcMAC,
                                     const QHostAddress &srcIP,
                                     const QByteArray &dstMAC,
                                     const QHostAddress &dstIP);

private:
    static quint16 CalcIPChecksum(const unsigned char *data, int length);

    static quint16 CalcUDPChecksum(const unsigned char *ipHeader,
                                   const unsigned char *udpPacket,
                                   int udpLength);
};
