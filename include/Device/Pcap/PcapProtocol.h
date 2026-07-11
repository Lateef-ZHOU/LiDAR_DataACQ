#pragma once
#include <cstring>
#include <mutex>
#include <vector>
#include <QByteArray>
#include <QtGlobal>
#include "Device/ProtocolBase.h"
#include "Device/Pcap/PcapInfo.h" // 网络词汇底座（MAC/IPv4 值对象 + 四层信封 struct）+ PcapParams（连接参数——feed/wrap 按次借，本类不持）

// ============================================================
// PcapProtocol — IP/UDP/ARP 传输层协议处理器（裁决 + ARP 表 + 组包组合）
//
// 本类曾名 DAQNet。2026-07-11 词汇底座下沉 PcapInfo.h 之后，本类只剩三件事（对称 SerialProtocol）：
//   · RX（feed）：pcap 已交付完整以太帧，PcapSession 把它**原样** feed 进来 → 按 EtherType
//     字段分派（数据自带类型标签，switch 即分派点）：IPv4 剥头 accept(payload)；ARP（不关心
//     发送者是谁，只看是否冲本机来——target IP 为门）问到本机的请求造应答 reject 回送、
//     答给本机的应答记表，其余 drop。
//   · TX（wrap）：意图 payload（设备命令）→ 完整 UDP 帧；目的 MAC 走生效序（查表 ?: 配置）。
//   · ARP 表 arpTable_（IP→MAC 表项列表：find 覆盖 / 无则 append；协议状态非配置——"字节流
//     自己的知识"，SerialProtocol::buffer_ 判例）。2026-07-07 拆 peerMAC_ 自学的判据是"配置
//     给得了就不自学"（当时只有不答 ARP 的采集卡）；2026-07-11 UDP 云台（答 ARP、可后开机）
//     把答案改了——配置给不了的部分回归学习，判据未变。**学习项压配置**：活网络的自证 >
//     人的假设；表随会话生灭 = 免费过期语义。
//
// 组包 = 信封逐层 write 的组合（分层是"装着一种"不是"是一种"——组合非继承，无虚函数）；
// 帧内字段的偏移/校验和/固定值全部归各层 struct（PcapInfo.h），本类不再有裸偏移算术。
// 信封六元组随 PcapParams 按次递入（"处理器不带参数"裁决不变）。
// ============================================================
class PcapProtocol final : public Protocol<PcapParams>
{
public:
    // ── RX：完整以太帧原样喂入 → 按 EtherType 裁决（造 ARP 应答的本机身份从参数取）──
    [[nodiscard]] Processed feed(const QByteArray &frame, const PcapParams &params) override
    {
        if (frame.size() < EtherHeader::Size)
            return drop();
        const auto *packet = reinterpret_cast<const unsigned char *>(frame.constData());
        switch (EtherHeader::read(packet).type)
        {
        case EtherHeader::TypeIPv4:
            return accept(extractUDPPayload(packet, frame.size()));
        case EtherHeader::TypeARP:
        {
            if (frame.size() < EtherHeader::Size + ArpBody::Size)
                return drop();
            const ArpBody arp = ArpBody::read(packet + EtherHeader::Size);
            // 处理 ARP 不关心发送者是谁——只看"这帧是不是冲本机来的"（target IP）：
            if (arp.op == ArpBody::OpRequest && arp.targetIP == params.hostIPv4)
                return reject(buildARPReply(params, arp)); // 问到本机 → 造应答回送
            if (arp.op == ArpBody::OpReply && arp.targetIP == params.hostIPv4)
                learn(arp.senderIP, arp.senderMAC); // 答给本机 → 记表（发送者自报 IP→MAC，是谁记谁）
            return drop();
        }
        default:
            return drop();
        }
    }

    // ── TX 信封：设备命令 payload → 完整 UDP 帧（六元组即会话参数本身，按次借用；目的 MAC
    // 走生效序 effectiveMAC）。目的 MAC 未知（未配置且未学到）返空，pacSend 据此失败。
    // （send-miss 主动补射 = TX Verdict 词汇页，待新设备到货落地。）
    [[nodiscard]] QByteArray wrap(const QByteArray &payload, const PcapParams &params) const override
    {
        return buildUDPPacket(params.ifaceInfo.macAddress, effectiveMAC(params), params.hostIPv4,
                              params.deviceIPv4, params.hostPort, params.devicePort, payload);
    }

    // ── 连接期 ARP 探测帧（PcapSession::open 尾部 fire-and-forget 直发）：以太广播 + OPER=请求，
    // 问设备 IP 的 MAC。词汇归协议、时机归生命周期所有者（open）；应答回流 feed 记表。
    // 不答 ARP 的设备（采集卡）石沉大海零伤害——静态表项（配置）照常生效。
    [[nodiscard]] static QByteArray buildARPRequest(const PcapParams &params)
    {
        return buildARPFrame(MAC::broadcast(), params.ifaceInfo.macAddress,
                             {ArpBody::OpRequest, params.ifaceInfo.macAddress, params.hostIPv4,
                              MAC{}, params.deviceIPv4});
    }

private:
    // ── 出向组包：信封逐层 write（载荷先落位——UDP 校验和覆盖它）──────
    [[nodiscard]] static QByteArray buildUDPPacket(const MAC &srcMAC, const MAC &dstMAC,
                                                   const IPv4 &srcIPv4, const IPv4 &dstIPv4,
                                                   const quint16 srcPort, const quint16 dstPort,
                                                   const QByteArray &payload)
    {
        if (dstMAC.isNull())
            return {}; // 目的 MAC 未知（未配置且未学到）：拒发，pacSend 据此失败
        constexpr int headerSize = EtherHeader::Size + IPv4Header::Size + UdpHeader::Size; // 42
        QByteArray packet(headerSize + payload.size(), Qt::Uninitialized);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        std::memcpy(d + headerSize, payload.constData(), payload.size());
        EtherHeader{dstMAC, srcMAC, EtherHeader::TypeIPv4}.write(d);
        const auto udpLen = static_cast<quint16>(UdpHeader::Size + payload.size());
        const IPv4Header ip{static_cast<quint16>(IPv4Header::Size + udpLen), IPv4Header::ProtoUDP, srcIPv4, dstIPv4};
        ip.write(d + EtherHeader::Size);
        UdpHeader{srcPort, dstPort, udpLen}.write(d + EtherHeader::Size + IPv4Header::Size, ip);
        return packet;
    }

    // 造 ARP 应答（问到本机的请求 → 以太单播回问方；sender=本机，target=问方——从请求体镜像）。
    [[nodiscard]] static QByteArray buildARPReply(const PcapParams &params, const ArpBody &request)
    {
        return buildARPFrame(request.senderMAC, params.ifaceInfo.macAddress,
                             {ArpBody::OpReply, params.ifaceInfo.macAddress, params.hostIPv4,
                              request.senderMAC, request.senderIP});
    }

    // ARP 帧 = 以太信封 + 报文体（两层 write 组合）。
    [[nodiscard]] static QByteArray buildARPFrame(const MAC &etherDst, const MAC &etherSrc, const ArpBody &body)
    {
        QByteArray packet(EtherHeader::Size + ArpBody::Size, Qt::Uninitialized);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        EtherHeader{etherDst, etherSrc, EtherHeader::TypeARP}.write(d);
        body.write(d + EtherHeader::Size);
        return packet;
    }

    // 剥以太/IP/UDP 头，payload 零拷贝成视图：指向 pcap 缓冲，同步分派（→ Collector::doFeed 深拷）内有效。
    // 载荷长以 UDP 头长度字段为准，不按帧长切——以太帧短于 60B 会被物理层垫底，按帧长切会把
    // 垫底字节当载荷（大包采集卡踩不到，小载荷设备必踩）；字段异常按帧内可用量收窄，不越界。
    [[nodiscard]] static QByteArray extractUDPPayload(const unsigned char *packet, const qsizetype frameSize)
    {
        constexpr int payloadOffset = EtherHeader::Size + IPv4Header::Size + UdpHeader::Size;
        if (frameSize < payloadOffset)
            return {};
        const qsizetype declared = UdpHeader::read(packet + EtherHeader::Size + IPv4Header::Size).len - UdpHeader::Size;
        return QByteArray::fromRawData(reinterpret_cast<const char *>(packet + payloadOffset),
                                       qBound<qsizetype>(0, declared, frameSize - payloadOffset));
    }

    // ── ARP 表（协议状态："字节流自己的知识"）────────────────
    // 表项 = 发送者自报的 IP→MAC 映射。学习端不关心对端配置是谁（键 = 帧内 sender IP，是谁
    // 记谁）；消费端 effectiveMAC 按 params.deviceIPv4 查询。feed [worker] 写、wrap [主] 读，
    // 互斥内同步（mutable：const = 可并发调用的入口白名单，SleepSession 判例；ARP 帧稀有 +
    // 命令低频，锁竞争趋零）。表随会话生灭 = 免费过期语义，不设定时器。
    struct ARPEntry
    {
        IPv4 ipv4;
        MAC mac;
    };

    // 记表：先 find（已有表项覆盖——设备重启/换网卡换 MAC 即刷新），无则 append。
    void learn(const IPv4 ipv4, const MAC &mac)
    {
        std::lock_guard lk(arpMutex_);
        for (auto &e : arpTable_)
            if (e.ipv4 == ipv4)
            {
                e.mac = mac;
                return;
            }
        arpTable_.push_back({ipv4, mac});
    }

    [[nodiscard]] MAC lookup(const IPv4 ipv4) const
    {
        std::lock_guard lk(arpMutex_);
        for (const auto &e : arpTable_)
            if (e.ipv4 == ipv4)
                return e.mac;
        return {};
    }

    // 生效 MAC（学习项压配置：活网络的自证 > 人的假设）。配置槽 = 静态表项——不答 ARP 的
    // 设备（采集卡）全靠它；isNull = 未配置，由封包守卫按"未知"拒发。
    [[nodiscard]] MAC effectiveMAC(const PcapParams &params) const
    {
        const MAC learned = lookup(params.deviceIPv4);
        return learned.isNull() ? params.deviceMAC : learned;
    }

    mutable std::mutex arpMutex_;
    std::vector<ARPEntry> arpTable_;
};
