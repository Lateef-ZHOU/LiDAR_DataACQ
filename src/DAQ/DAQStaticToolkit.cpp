#include "DAQStaticToolkit.h"

// clang-format off  --  顺序敏感：WinSock2.h 必须在 Windows.h 之前
#include <pcap.h>
#include <WinSock2.h>
// clang-format on

// ============================================================
// sendUDPPacket
// ============================================================
bool DAQStaticToolkit::sendUDPPacket(pcap_t *const pcapHandle_, const QByteArray &srcMAC, const QByteArray &dstMAC,
                                     const quint32 &srcIPv4, const quint32 &dstIPv4, const quint16 &srcPort,
                                     const quint16 &dstPort, const QByteArray &payload) {
    if (!pcapHandle_) { return false; }
    if (const QByteArray pkt = BuildUDPPacket(srcMAC, dstMAC, srcIPv4, dstIPv4, srcPort, dstPort, payload);
        pcap_sendpacket(pcapHandle_, reinterpret_cast<const u_char *>(pkt.constData()), static_cast<int>(pkt.size()))) {
        return false;
    }
    return true;
}

// ============================================================
// sendARPReply
// ============================================================
bool DAQStaticToolkit::sendARPReply(pcap_t *const pcapHandle_, const QByteArray &srcMAC, const quint32 &srcIP,
                                    const QByteArray &dstMAC, const quint32 &dstIP) {
    if (!pcapHandle_) { return false; }
    if (const QByteArray pkt = BuildARPPacket(srcMAC, dstMAC, srcIP, dstIP); pcap_sendpacket(
        pcapHandle_, reinterpret_cast<const u_char *>(pkt.constData()), static_cast<int>(pkt.size()))) { return false; }
    return true;
}

// ============================================================
// BuildUDPPacket
//
// 构建完整的 Ethernet II / IPv4 / UDP 帧。
// 包结构：以太网头(14) + IP头(20) + UDP头(8) + Payload
// ============================================================
QByteArray DAQStaticToolkit::BuildUDPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC, const quint32 &srcIPv4,
                                            const quint32 &dstIPv4, const quint16 &srcPort, const quint16 &dstPort,
                                            const QByteArray &payload) {
    const int totalLen = 14 + 20 + 8 + static_cast<int>(payload.size());
    QByteArray packet(totalLen, 0);
    auto *d = reinterpret_cast<unsigned char *>(packet.data());
    int off = 0;

    // ── 以太网帧头 (14 字节) ─────────────────────────────────────
    std::memcpy(d + off, dstMAC.constData(), 6);
    off += 6;
    std::memcpy(d + off, srcMAC.constData(), 6);
    off += 6;
    d[off++] = 0x08;
    d[off++] = 0x00; // EtherType = IPv4

    // ── IP 头 (20 字节) ──────────────────────────────────────────
    const int ipStart = off;
    d[off++] = 0x45; // version=4, IHL=5
    d[off++] = 0x00; // DSCP/ECN
    const quint16 ipTotalLen = 20 + 8 + static_cast<quint16>(payload.size());
    d[off++] = ipTotalLen >> 8 & 0xFF;
    d[off++] = ipTotalLen & 0xFF;
    d[off++] = 0x00;
    d[off++] = 0x01; // Identification
    d[off++] = 0x40;
    d[off++] = 0x00; // Flags(DF) + Fragment Offset
    d[off++] = 64; // TTL
    d[off++] = 17; // Protocol = UDP
    const int ipCsumOff = off;
    d[off++] = 0x00;
    d[off++] = 0x00; // Checksum (filled later)
    d[off++] = srcIPv4 >> 24 & 0xFF;
    d[off++] = srcIPv4 >> 16 & 0xFF;
    d[off++] = srcIPv4 >> 8 & 0xFF;
    d[off++] = srcIPv4 & 0xFF;
    d[off++] = dstIPv4 >> 24 & 0xFF;
    d[off++] = dstIPv4 >> 16 & 0xFF;
    d[off++] = dstIPv4 >> 8 & 0xFF;
    d[off++] = dstIPv4 & 0xFF;
    const quint16 ipCsum = CalcIPChecksum(d + ipStart, 20);
    d[ipCsumOff] = ipCsum >> 8 & 0xFF;
    d[ipCsumOff + 1] = ipCsum & 0xFF;

    // ── UDP 头 (8 字节) ──────────────────────────────────────────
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
    d[off++] = 0x00; // Checksum (filled later)

    // ── Payload ──────────────────────────────────────────────────
    std::memcpy(d + off, payload.constData(), payload.size());

    const quint16 udpCsum = CalcUDPChecksum(d + ipStart, d + udpStart, udpLen);
    d[udpCsumOff] = udpCsum >> 8 & 0xFF;
    d[udpCsumOff + 1] = udpCsum & 0xFF;

    return packet;
}

// ============================================================
// BuildARPPacket
//
// 构建 ARP 应答帧（操作码 = 2，共 42 字节）。
// ============================================================
QByteArray DAQStaticToolkit::BuildARPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC, const quint32 &srcIPv4,
                                            const quint32 &dstIPv4) {
    if (srcMAC.size() != 6 || dstMAC.size() != 6) return {};

    QByteArray packet(42, 0);
    auto *d = reinterpret_cast<unsigned char *>(packet.data());
    int off = 0;

    // 以太网帧头
    std::memcpy(d + off, dstMAC.constData(), 6);
    off += 6;
    std::memcpy(d + off, srcMAC.constData(), 6);
    off += 6;
    d[off++] = 0x08;
    d[off++] = 0x06; // EtherType = ARP

    // ARP 消息
    d[off++] = 0x00;
    d[off++] = 0x01; // Hardware type = Ethernet
    d[off++] = 0x08;
    d[off++] = 0x00; // Protocol type = IPv4
    d[off++] = 0x06; // HW addr length
    d[off++] = 0x04; // Proto addr length
    d[off++] = 0x00;
    d[off++] = 0x02; // Opcode = Reply
    std::memcpy(d + off, srcMAC.constData(), 6);
    off += 6;
    d[off++] = srcIPv4 >> 24 & 0xFF;
    d[off++] = srcIPv4 >> 16 & 0xFF;
    d[off++] = srcIPv4 >> 8 & 0xFF;
    d[off++] = srcIPv4 & 0xFF;
    std::memcpy(d + off, dstMAC.constData(), 6);
    off += 6;
    d[off++] = dstIPv4 >> 24 & 0xFF;
    d[off++] = dstIPv4 >> 16 & 0xFF;
    d[off++] = dstIPv4 >> 8 & 0xFF;
    d[off] = dstIPv4 & 0xFF;

    return packet;
}

// ============================================================
// CalcIPChecksum / CalcUDPChecksum  （私有辅助）
// ============================================================
quint16 DAQStaticToolkit::CalcIPChecksum(const unsigned char *data, const int length) {
    quint32 sum = 0;
    for (int i = 0; i < length; i += 2) sum += static_cast<quint16>(data[i]) << 8 | data[i + 1];
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return static_cast<quint16>(~sum);
}

// ── 协议包构造 ──────────────────────────────────────────────
QByteArray DAQStaticToolkit::buildParamsGain(const quint16 gain) {
    QByteArray p;
    p.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    p.append(static_cast<char>(0x02));
    p.append(static_cast<char>(gain >> 8 & 0xFF));
    p.append(static_cast<char>(gain & 0xFF));
    return p;
}

QByteArray DAQStaticToolkit::buildParamsMaxValue(const quint16 maxValue) {
    QByteArray p;
    p.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    p.append(static_cast<char>(0x03));
    p.append(static_cast<char>(maxValue >> 8 & 0xFF));
    p.append(static_cast<char>(maxValue & 0xFF));
    return p;
}

QByteArray DAQStaticToolkit::buildParamsDuration(const quint16 durationSec) {
    QByteArray p;
    p.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    p.append(static_cast<char>(0x04));
    p.append(static_cast<char>(durationSec >> 8 & 0xFF));
    p.append(static_cast<char>(durationSec & 0xFF));
    return p;
}
