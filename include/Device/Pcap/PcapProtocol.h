#pragma once
#include <atomic>
#include <cstring>
#include <utility>
#include <QByteArray>
#include <QString>
#include <QtEndian>
#include <QtGlobal>
#include "Device/ProtocolBase.h"

// ============================================================
// PcapProtocol — IP/UDP/ARP 传输层协议（framing 内核 + 有状态 RX 处理器，一体）
//
// 本类曾名 DAQNet（namespace 升级成 class 并与处理器彻底合并）：所有网络传输知识收在此（对称 SerialProtocol）。
//   · framing（静态）：readEtherType / extractARPSender / extractUDPPayload / IP·UDP 校验和 /
//                      buildUDPPacket / buildARPPacket——全部 private，外部只碰 feed / wrap / formatIPv4。
//   · RX（实例）：作为 ProtocolBase。pcap 已交付完整以太帧，PcapSession 把它**原样** feed 进来 →
//                 IPv4：剥头 accept(payload)；ARP：造应答 reject(arp 包，裁决分派经 doSend 直发回送)；其余 drop。
//                 造 ARP 应答需本机 MAC/IP，故实例持之（ctor 从会话参数注入）。
//   · TX（wrap）：意图 payload（设备命令）→ 完整 UDP 帧。信封六元组里唯一天生不知道的是**对端 MAC**
//                 ——那是链路自维护知识，恰由 RX 顺路学（来包源 MAC / ARP 请求 sender），学到前 wrap
//                 返空（pacSend 失败）：设备还没开口，本来就没资格朝它单播。
//
// 只放 RFC 定义的、不随设备变的东西（ARP / IPv4+UDP 封包 / 校验和）；具体 payload 内容是随卡走的
// 型号词汇——启动包 p0/p1 与参数下发（gain/duration 等）全体收口官邸（HfnlDevice::acqCommands / sendParams）。
// ============================================================
class PcapProtocol : public ProtocolBase
{
public:
    PcapProtocol(QByteArray hostMAC, const quint32 hostIPv4, const quint16 hostPort,
           const quint32 deviceIPv4, const quint16 devicePort)
        : hostMAC_(std::move(hostMAC)), hostIPv4_(hostIPv4), hostPort_(hostPort),
          deviceIPv4_(deviceIPv4), devicePort_(devicePort) {}

    // ── RX：完整以太帧原样喂入 → 按 EtherType 裁决（顺路学对端 MAC——链路自维护）──
    [[nodiscard]] Processed feed(const QByteArray &frame) override
    {
        const auto *packet = reinterpret_cast<const unsigned char *>(frame.constData());
        switch (readEtherType(packet))
        {
        case EtherTypeIPv4:
            // BPF 过滤器已限定 src host = 设备 IP，来包源 MAC（偏移 6）即设备 MAC。
            peerMAC_.store(packMAC(packet + 6), std::memory_order_relaxed);
            return accept(extractUDPPayload(packet, frame.size()));
        case EtherTypeARP:
        {
            const auto sender = extractARPSender(packet);
            if (sender.ipv4 == deviceIPv4_) // 设备在问路 → 它的 sender MAC 就是对端 MAC
                peerMAC_.store(packMAC(reinterpret_cast<const unsigned char *>(sender.mac.constData())),
                               std::memory_order_relaxed);
            return reject(buildARPPacket(hostMAC_, sender.mac, hostIPv4_, sender.ipv4));
        }
        default:
            return drop();
        }
    }

    // ── TX 信封：设备命令 payload → 完整 UDP 帧（六元组：MAC×2 + IP×2 + 端口×2）──
    // 对端 MAC 未学到（设备尚无来包 / ARP）→ 返空，pacSend 据此失败。const + 原子读：
    // 与 worker 侧 feed 的原子写并发安全（MAC 六字节装进一个 quint64，天然免撕裂）。
    [[nodiscard]] QByteArray wrap(const QByteArray &payload) const override
    {
        const quint64 mac = peerMAC_.load(std::memory_order_relaxed);
        if (!mac)
            return {};
        return buildUDPPacket(hostMAC_, unpackMAC(mac), hostIPv4_, deviceIPv4_, hostPort_, devicePort_, payload);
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

    // ── MAC ↔ quint64（六字节装一字，好让 peerMAC_ 走原子——feed[worker] 写 / wrap[主] 读免撕裂）──
    [[nodiscard]] static quint64 packMAC(const unsigned char *p)
    {
        quint64 v = 0;
        for (int i = 0; i < 6; ++i)
            v = v << 8 | p[i];
        return v;
    }
    [[nodiscard]] static QByteArray unpackMAC(quint64 v)
    {
        char b[6];
        for (int i = 5; i >= 0; --i, v >>= 8)
            b[i] = static_cast<char>(v & 0xFF);
        return {b, 6};
    }

    QByteArray hostMAC_;   // 本机 MAC（造 ARP 应答 / UDP 信封源地址）
    quint32 hostIPv4_;     // 本机 IP（同上）
    quint16 hostPort_;     // 本机端口（UDP 信封源端口）
    quint32 deviceIPv4_;   // 设备 IP（UDP 信封目的地址 + ARP 学习的身份校验）
    quint16 devicePort_;   // 设备端口（UDP 信封目的端口）
    std::atomic<quint64> peerMAC_{0}; // 设备 MAC（链路自维护：RX 顺路学；0=未学到，wrap 拒发）
};
