#pragma once
#include <cstring>
#include <utility>
#include <QByteArray>
#include <QString>
#include <QtEndian>
#include <QtGlobal>
#include "Protocol/ProtocolProcessor.h"

// ============================================================
// DAQNet — IP/UDP/ARP 传输层协议（framing 内核 + 有状态 RX 处理器，一体）
//
// namespace 升级成 class 并与 DAQNetProcessor 彻底合并（对称 PelcoD）：所有 DAQNet 知识收在此。
//   · framing（静态）：readEtherType / extractARPSender / IP·UDP 校验和 / buildUDPPacket / buildARPPacket；
//                      其中仅 buildUDPPacket 对外（PcapSession::sendPayload 出向封命令），余皆 private。
//   · RX（实例）：作为 ProtocolProcessor。pcap 已交付完整以太帧，PcapSession 把它**原样** feed 进来 →
//                 IPv4：剥头 accept(payload)；ARP：造应答 reject(arp 包，交 Session::replyARP 回送)；其余 drop。
//                 造 ARP 应答需本机 MAC/IP，故实例持之（ctor 从会话参数注入）。
//
// 只放 RFC 定义的、不随设备变的东西（ARP / IPv4+UDP 封包 / 校验和）；具体 payload 内容（gain/duration
// 等设备参数）属"设备指令层"，由 PcapDevice / 调用方持有。
// ============================================================
class DAQNet : public ProtocolProcessor
{
public:
    DAQNet(QByteArray hostMAC, const quint32 hostIPv4)
        : hostMAC_(std::move(hostMAC)), hostIPv4_(hostIPv4) {}

    // ── RX：完整以太帧原样喂入 → 按 EtherType 裁决 ──
    [[nodiscard]] Processed feed(const QByteArray &frame) override
    {
        const auto *packet = reinterpret_cast<const unsigned char *>(frame.constData());
        switch (readEtherType(packet))
        {
        case EtherTypeIPv4:
            // 剥以太/IP/UDP 头，payload 零拷贝上抛：视图指向 pcap 缓冲，同步分派（→ Result::feed 深拷）内有效。
            return accept(QByteArray::fromRawData(frame.constData() + IPv4UDPPayloadOffset,
                                                  frame.size() - IPv4UDPPayloadOffset));
        case EtherTypeARP:
        {
            const auto sender = extractARPSender(packet);
            return reject(buildARPPacket(hostMAC_, sender.mac, hostIPv4_, sender.ipv4));
        }
        default:
            return drop();
        }
    }

    // ── IPv4 文本形（点分十进制）：协议文本知识归协议层。BPF 过滤串 / 状态栏展示共用。──
    [[nodiscard]] static QString formatIPv4(const quint32 ip)
    {
        return QString::asprintf("%u.%u.%u.%u", ip >> 24 & 0xFF, ip >> 16 & 0xFF, ip >> 8 & 0xFF, ip & 0xFF);
    }

    // ── 出向：UDP 完整封包（PcapSession::sendPayload 把命令 payload 封帧上线）──
    [[nodiscard]] static QByteArray buildUDPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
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

private:
    // ── 包结构常量 ──────────────────────────────────────
    static constexpr int EthernetHeaderSize = 14;
    static constexpr int IPv4HeaderSize     = 20;
    static constexpr int UDPHeaderSize      = 8;
    static constexpr int IPv4UDPPayloadOffset = EthernetHeaderSize + IPv4HeaderSize + UDPHeaderSize; // 42
    static constexpr int EtherTypeOffset    = 12;
    static constexpr int ARPSenderMACOffset = 22;
    static constexpr int ARPSenderIPOffset  = 28;

    static constexpr quint16 EtherTypeIPv4 = 0x0800;
    static constexpr quint16 EtherTypeARP  = 0x0806;

    // ── 以太帧字段提取 ──────────────────────────────────
    [[nodiscard]] static quint16 readEtherType(const unsigned char *packet)
    {
        return qFromBigEndian<quint16>(packet + EtherTypeOffset);
    }

    struct ARPSender
    {
        QByteArray mac;
        quint32 ipv4;
    };

    [[nodiscard]] static ARPSender extractARPSender(const unsigned char *packet)
    {
        return {
            QByteArray(reinterpret_cast<const char *>(packet + ARPSenderMACOffset), 6),
            qFromBigEndian<quint32>(packet + ARPSenderIPOffset)
        };
    }

    // ── 校验和 ──────────────────────────────────────────
    [[nodiscard]] static quint16 calcIPChecksum(const unsigned char *data, const int length)
    {
        quint32 sum = 0;
        for (int i = 0; i < length; i += 2)
            sum += static_cast<quint16>(data[i]) << 8 | data[i + 1];
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }

    [[nodiscard]] static quint16 calcUDPChecksum(const unsigned char *ipHeader,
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

    [[nodiscard]] static QByteArray buildARPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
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

    QByteArray hostMAC_; // 本机 MAC（造 ARP 应答用）
    quint32 hostIPv4_;   // 本机 IP（造 ARP 应答用）
};
