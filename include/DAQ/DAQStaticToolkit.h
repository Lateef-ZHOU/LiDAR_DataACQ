#pragma once
#include <pcap.h>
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

public:
    // ── 以太网帧发送 ─────────────────────────────────────────────
    [[nodiscard]] static bool sendUDPPacket(pcap_t *, const QByteArray &srcMAC, const QByteArray &dstMAC, const quint32 &srcIPv4,
                              const quint32 &dstIPv4, const quint16 &srcPort, const quint16 &dstPort,
                              const QByteArray &payload);

    // 发送 ARP 应答
    [[nodiscard]] static bool sendARPReply(pcap_t *, const QByteArray &srcMAC, const quint32 &srcIP, const QByteArray &dstMAC,
                             const quint32 &dstIP);

    // ── 协议包构造（静态，返回 QByteArray）───────────────────────
    [[nodiscard]] static QByteArray buildParamsGain(quint16 gain);
    [[nodiscard]] static QByteArray buildParamsMaxValue(quint16 maxValue);
    [[nodiscard]] static QByteArray buildParamsDuration(quint16 durationSec);

private:
    // 构建完整的 Ethernet II / IPv4 / UDP 帧（含 IP 与 UDP 校验和）
    [[nodiscard]] static QByteArray BuildUDPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC, const quint32 &srcIPv4,
                                     const quint32 &dstIPv4, const quint16 &srcPort, const quint16 &dstPort,
                                     const QByteArray &payload);

    // 构建 ARP 应答帧（操作码 = 2）
    [[nodiscard]] static QByteArray BuildARPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC, const quint32 &srcIPv4,
                                     const quint32 &dstIPv4);

private:
    [[nodiscard]] static quint16 CalcIPChecksum(const unsigned char *data, int length);

    [[nodiscard]] static quint16 CalcUDPChecksum(const unsigned char *ipHeader, const unsigned char *udpPacket, int udpLength);
};
