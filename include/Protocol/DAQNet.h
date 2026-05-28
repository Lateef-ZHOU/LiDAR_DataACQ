#pragma once
#include <cstring>
#include <QByteArray>
#include <QtEndian>
#include <QtGlobal>

// ============================================================
// DAQNet — IP/UDP/ARP 协议层（framing 原语）
//
// 只放 RFC 定义的、不会随设备变的东西：
//   · ARP 请求/应答帧
//   · IPv4 + UDP 完整封包
//   · IP / UDP 校验和
//
// 具体 payload 内容（gain/maxValue/duration 等设备参数）
// 属于"设备指令层"，由 PcapDevice / 调用方持有。
// ============================================================
namespace DAQNet
{
    // ── 包结构常量 ──────────────────────────────────────
    constexpr int EthernetHeaderSize = 14;
    constexpr int IPv4HeaderSize     = 20;
    constexpr int UDPHeaderSize      = 8;
    constexpr int IPv4UDPPayloadOffset = EthernetHeaderSize + IPv4HeaderSize + UDPHeaderSize; // 42
    constexpr int EtherTypeOffset    = 12;
    constexpr int ARPSenderMACOffset = 22;
    constexpr int ARPSenderIPOffset  = 28;

    constexpr quint16 EtherTypeIPv4 = 0x0800;
    constexpr quint16 EtherTypeARP  = 0x0806;

    // ── 以太帧字段提取 ──────────────────────────────────
    [[nodiscard]] inline quint16 readEtherType(const unsigned char *packet)
    {
        return qFromBigEndian<quint16>(packet + EtherTypeOffset);
    }

    struct ARPSender
    {
        QByteArray mac;
        quint32 ipv4;
    };

    [[nodiscard]] inline ARPSender extractARPSender(const unsigned char *packet)
    {
        return {
            QByteArray(reinterpret_cast<const char *>(packet + ARPSenderMACOffset), 6),
            qFromBigEndian<quint32>(packet + ARPSenderIPOffset)
        };
    }

    // ── 校验和 ──────────────────────────────────────────
    [[nodiscard]] inline quint16 calcIPChecksum(const unsigned char *data, const int length)
    {
        quint32 sum = 0;
        for (int i = 0; i < length; i += 2)
            sum += static_cast<quint16>(data[i]) << 8 | data[i + 1];
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }

    [[nodiscard]] inline quint16 calcUDPChecksum(const unsigned char *ipHeader,
                                                 const unsigned char *udpPacket,
                                                 const int udpLength)
    {
        quint32 sum = 0;
        sum += static_cast<quint16>(ipHeader[12]) << 8 | ipHeader[13];
        sum += static_cast<quint16>(ipHeader[14]) << 8 | ipHeader[15];
        sum += static_cast<quint16>(ipHeader[16]) << 8 | ipHeader[17];
        sum += static_cast<quint16>(ipHeader[18]) << 8 | ipHeader[19];
        sum += 17;
        sum += udpLength;
        for (int i = 0; i < udpLength - 1; i += 2)
            sum += static_cast<quint16>(udpPacket[i]) << 8 | udpPacket[i + 1];
        if (udpLength & 1)
            sum += static_cast<quint16>(udpPacket[udpLength - 1]) << 8;
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }

    [[nodiscard]] inline QByteArray buildUDPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 srcIPv4, const quint32 dstIPv4,
                                                   const quint16 srcPort, const quint16 dstPort,
                                                   const QByteArray &payload)
    {
        const int totalLen = 14 + 20 + 8 + static_cast<int>(payload.size());
        QByteArray packet(totalLen, 0);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        int off = 0;
        // 以太网头
        std::memcpy(d + off, dstMAC.constData(), 6); off += 6;
        std::memcpy(d + off, srcMAC.constData(), 6); off += 6;
        d[off++] = 0x08;
        d[off++] = 0x00;
        // IP 头
        const int ipStart = off;
        d[off++] = 0x45;
        d[off++] = 0x00;
        const quint16 ipTotalLen = 20 + 8 + static_cast<quint16>(payload.size());
        d[off++] = ipTotalLen >> 8 & 0xFF;
        d[off++] = ipTotalLen & 0xFF;
        d[off++] = 0x00;
        d[off++] = 0x01;
        d[off++] = 0x40;
        d[off++] = 0x00;
        d[off++] = 64;
        d[off++] = 17;
        const int ipCsumOff = off;
        d[off++] = 0x00;
        d[off++] = 0x00;
        d[off++] = srcIPv4 >> 24 & 0xFF;
        d[off++] = srcIPv4 >> 16 & 0xFF;
        d[off++] = srcIPv4 >> 8 & 0xFF;
        d[off++] = srcIPv4 & 0xFF;
        d[off++] = dstIPv4 >> 24 & 0xFF;
        d[off++] = dstIPv4 >> 16 & 0xFF;
        d[off++] = dstIPv4 >> 8 & 0xFF;
        d[off++] = dstIPv4 & 0xFF;
        const quint16 ipCsum = calcIPChecksum(d + ipStart, 20);
        d[ipCsumOff] = ipCsum >> 8 & 0xFF;
        d[ipCsumOff + 1] = ipCsum & 0xFF;
        // UDP 头
        const int udpStart = off;
        d[off++] = srcPort >> 8 & 0xFF;
        d[off++] = srcPort & 0xFF;
        d[off++] = dstPort >> 8 & 0xFF;
        d[off++] = dstPort & 0xFF;
        const quint16 udpLen = 8 + static_cast<quint16>(payload.size());
        d[off++] = udpLen >> 8 & 0xFF;
        d[off++] = udpLen & 0xFF;
        const int udpCsumOff = off;
        d[off++] = 0x00;
        d[off++] = 0x00;
        std::memcpy(d + off, payload.constData(), payload.size());
        const quint16 udpCsum = calcUDPChecksum(d + ipStart, d + udpStart, udpLen);
        d[udpCsumOff] = udpCsum >> 8 & 0xFF;
        d[udpCsumOff + 1] = udpCsum & 0xFF;
        return packet;
    }

    [[nodiscard]] inline QByteArray buildARPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 srcIPv4, const quint32 dstIPv4)
    {
        if (srcMAC.size() != 6 || dstMAC.size() != 6)
            return {};
        QByteArray packet(42, 0);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        int off = 0;
        std::memcpy(d + off, dstMAC.constData(), 6); off += 6;
        std::memcpy(d + off, srcMAC.constData(), 6); off += 6;
        d[off++] = 0x08;
        d[off++] = 0x06;
        d[off++] = 0x00;
        d[off++] = 0x01;
        d[off++] = 0x08;
        d[off++] = 0x00;
        d[off++] = 0x06;
        d[off++] = 0x04;
        d[off++] = 0x00;
        d[off++] = 0x02;
        std::memcpy(d + off, srcMAC.constData(), 6); off += 6;
        d[off++] = srcIPv4 >> 24 & 0xFF;
        d[off++] = srcIPv4 >> 16 & 0xFF;
        d[off++] = srcIPv4 >> 8 & 0xFF;
        d[off++] = srcIPv4 & 0xFF;
        std::memcpy(d + off, dstMAC.constData(), 6); off += 6;
        d[off++] = dstIPv4 >> 24 & 0xFF;
        d[off++] = dstIPv4 >> 16 & 0xFF;
        d[off++] = dstIPv4 >> 8 & 0xFF;
        d[off] = dstIPv4 & 0xFF;
        return packet;
    }
}
