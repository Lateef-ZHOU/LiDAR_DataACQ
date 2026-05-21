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
    // ── 协议包构造（静态，返回 QByteArray）───────────────────────
    [[nodiscard]] static QByteArray buildUDPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 &srcIPv4, const quint32 &dstIPv4,
                                                   const quint16 &srcPort, const quint16 &dstPort,
                                                   const QByteArray &payload);

    [[nodiscard]] static QByteArray buildARPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 &srcIPv4, const quint32 &dstIPv4);

    [[nodiscard]] static QByteArray buildParamsGain(quint16 gain);
    [[nodiscard]] static QByteArray buildParamsMaxValue(quint16 maxValue);
    [[nodiscard]] static QByteArray buildParamsDuration(quint16 durationSec);

private:
    [[nodiscard]] static quint16 CalcIPChecksum(const unsigned char *data, int length);

    [[nodiscard]] static quint16 CalcUDPChecksum(const unsigned char *ipHeader, const unsigned char *udpPacket, int udpLength);
};
