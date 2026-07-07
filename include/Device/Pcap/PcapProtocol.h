#pragma once
#include <cstring>
#include <QByteArray>
#include <QString>
#include <QtEndian>
#include <QtGlobal>
#include "Device/ProtocolBase.h"
#include "Device/Pcap/PcapInfo.h" // PcapParams（连接参数——feed/wrap 按次借，本类不持）

// ============================================================
// PcapProtocol — IP/UDP/ARP 传输层协议（framing 内核 + 无状态处理器，一体）
//
// 本类曾名 DAQNet（namespace 升级成 class 并与处理器彻底合并）：所有网络传输知识收在此（对称 SerialProtocol）。
//   · framing：readEtherType / extractARPSender / extractUDPPayload / IP·UDP 校验和 /
//              buildUDPPacket / buildARPPacket——全部 private，外部只碰 feed / wrap / formatIPv4。
//   · RX（feed）：pcap 已交付完整以太帧，PcapSession 把它**原样** feed 进来 → IPv4：剥头
//                 accept(payload)；ARP：造应答 reject(arp 包，裁决分派经 doSend 直发回送)；其余 drop。
//   · TX（wrap）：意图 payload（设备命令）→ 完整 UDP 帧。
//   信封六元组（本机/设备 MAC/IP/端口）全部是 **Session 的连接知识**：随 PcapParams 按次递入，
//   本类零数据成员（无状态自证）——既不持拷贝（2026-07-07"处理器不带参数"裁决），更不设
//   RX 学习（同日"找 Session 要"裁决拆除 peerMAC_ 原子自学）。
//
// 只放 RFC 定义的、不随设备变的东西（ARP / IPv4+UDP 封包 / 校验和）；具体 payload 内容是随卡走的
// 型号词汇——启动包 p0/p1 与参数下发（gain/duration 等）全体收口官邸（HfnlDevice::acqCommands / sendParams）。
// ============================================================
class PcapProtocol final : public Protocol<PcapParams>
{
public:
    // ── RX：完整以太帧原样喂入 → 按 EtherType 裁决（造 ARP 应答的本机身份从参数取）──
    [[nodiscard]] Processed feed(const QByteArray &frame, const PcapParams &params) override
    {
        const auto *packet = reinterpret_cast<const unsigned char *>(frame.constData());
        switch (readEtherType(packet))
        {
        case EtherTypeIPv4:
            return accept(extractUDPPayload(packet, frame.size()));
        case EtherTypeARP:
        {
            const auto sender = extractARPSender(packet);
            return reject(buildARPPacket(params.ifaceInfo.macAddress, sender.mac, params.hostIPv4, sender.ipv4));
        }
        default:
            return drop();
        }
    }

    // ── TX 信封：设备命令 payload → 完整 UDP 帧（六元组即会话参数本身，按次借用）──
    // 封包失败（MAC 长度不对）返空，pacSend 据此失败。
    [[nodiscard]] QByteArray wrap(const QByteArray &payload, const PcapParams &params) const override
    {
        return buildUDPPacket(params.ifaceInfo.macAddress, params.deviceMAC, params.hostIPv4,
                              params.deviceIPv4, params.hostPort, params.devicePort, payload);
    }

    // ── IPv4 文本形（点分十进制）：协议文本知识归协议层。BPF 过滤串 / 状态栏展示共用。──
    [[nodiscard]] static QString formatIPv4(const quint32 ip)
    {
        return QString::asprintf("%u.%u.%u.%u", ip >> 24 & 0xFF, ip >> 16 & 0xFF, ip >> 8 & 0xFF, ip & 0xFF);
    }

private:
    // ── 出向：UDP 完整封包（wrap 专用——外部经 pacSend 走 wrap，不直接拼帧）──
    // 固定字段（EtherType / 版本 / IHL / ID / DF / TTL / 协议）编译期烤进 42B 头模板，一次 memcpy 落底；
    // 变量字段（MAC / 长度 / IP / 端口 / 校验和）按偏移大端补写。校验和最后算：模板里对应字段为 0，
    // 且 calc* 依赖的长度 / 地址 / payload 此时已全部就位。
    [[nodiscard]] static QByteArray buildUDPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 srcIPv4, const quint32 dstIPv4,
                                                   const quint16 srcPort, const quint16 dstPort,
                                                   const QByteArray &payload)
    {
        if (srcMAC.size() != 6 || dstMAC.size() != 6)
            return {};
        static constexpr unsigned char kHeader[IPv4UDPPayloadOffset] = {
            0, 0, 0, 0, 0, 0, /*dstMAC*/ 0, 0, 0, 0, 0, 0, /*srcMAC*/ 0x08, 0x00,             // 以太网：EtherType=IPv4
            0x45, 0x00, 0, 0, /*总长*/ 0x00, 0x01, 0x40, 0x00, 0x40, 0x11, 0, 0, /*IP 校验和*/ // IP：版本/IHL TOS ID DF TTL=64 协议=UDP
            0, 0, 0, 0, /*srcIP*/ 0, 0, 0, 0, /*dstIP*/                                        // IP：地址
            0, 0, /*srcPort*/ 0, 0, /*dstPort*/ 0, 0, /*UDP 长*/ 0, 0, /*UDP 校验和*/          // UDP
        };
        QByteArray packet(IPv4UDPPayloadOffset + payload.size(), Qt::Uninitialized);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        std::memcpy(d, kHeader, sizeof kHeader);
        std::memcpy(d + IPv4UDPPayloadOffset, payload.constData(), payload.size());
        std::memcpy(d, dstMAC.constData(), 6);
        std::memcpy(d + 6, srcMAC.constData(), 6);
        const auto udpLen = static_cast<quint16>(UDPHeaderSize + payload.size());
        qToBigEndian<quint16>(static_cast<quint16>(IPv4HeaderSize + udpLen), d + 16); // IP 总长
        qToBigEndian<quint32>(srcIPv4, d + 26);
        qToBigEndian<quint32>(dstIPv4, d + 30);
        qToBigEndian<quint16>(srcPort, d + 34);
        qToBigEndian<quint16>(dstPort, d + 36);
        qToBigEndian<quint16>(udpLen, d + 38);
        qToBigEndian<quint16>(calcIPChecksum(d + EthernetHeaderSize, IPv4HeaderSize), d + 24);
        qToBigEndian<quint16>(calcUDPChecksum(d + EthernetHeaderSize, d + 34, udpLen), d + 40);
        return packet;
    }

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

    // 剥以太/IP/UDP 头，payload 零拷贝成视图：指向 pcap 缓冲，同步分派（→ Result::feed 深拷）内有效。
    [[nodiscard]] static QByteArray extractUDPPayload(const unsigned char *packet, const qsizetype frameSize)
    {
        return QByteArray::fromRawData(reinterpret_cast<const char *>(packet + IPv4UDPPayloadOffset),
                                       frameSize - IPv4UDPPayloadOffset);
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

    // 固定字段（EtherType=ARP / HTYPE / PTYPE / HLEN / PLEN / OPER=应答）编译期烤进 42B 帧模板，
    // 一次 memcpy 落底；MAC / IP 按偏移补写（对仗 buildUDPPacket）。全帧无校验和，补完即成。
    [[nodiscard]] static QByteArray buildARPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 srcIPv4, const quint32 dstIPv4)
    {
        if (srcMAC.size() != 6 || dstMAC.size() != 6)
            return {};
        static constexpr unsigned char kFrame[EthernetHeaderSize + 28] = {                        // ARP 帧长 = 以太头 + 28
            0, 0, 0, 0, 0, 0, /*dstMAC*/ 0, 0, 0, 0, 0, 0, /*srcMAC*/ 0x08, 0x06,                 // 以太网：EtherType=ARP
            0x00, 0x01, 0x08, 0x00, 0x06, 0x04, 0x00, 0x02,                                       // ARP：HTYPE=以太 PTYPE=IPv4 HLEN=6 PLEN=4 OPER=应答
            0, 0, 0, 0, 0, 0, /*sender MAC*/ 0, 0, 0, 0, /*sender IP*/                            // 应答方（本机）
            0, 0, 0, 0, 0, 0, /*target MAC*/ 0, 0, 0, 0, /*target IP*/                            // 请求方
        };
        QByteArray packet(sizeof kFrame, Qt::Uninitialized);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        std::memcpy(d, kFrame, sizeof kFrame);
        std::memcpy(d, dstMAC.constData(), 6);
        std::memcpy(d + 6, srcMAC.constData(), 6);
        std::memcpy(d + 22, srcMAC.constData(), 6); // sender MAC = 本机
        qToBigEndian<quint32>(srcIPv4, d + 28);     // sender IP
        std::memcpy(d + 32, dstMAC.constData(), 6); // target MAC = 请求方
        qToBigEndian<quint32>(dstIPv4, d + 38);     // target IP
        return packet;
    }
};
