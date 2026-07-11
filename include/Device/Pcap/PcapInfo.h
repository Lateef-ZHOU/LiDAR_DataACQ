#pragma once
#include <array>
#include <cstring>
#include <memory>
#include <QByteArray>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QtEndian>
#include <QtGlobal>

// Windows 网卡枚举（顺序敏感）
// clang-format off  --  顺序敏感：WinSock2.h 必须在 Windows.h 之前
#include <WinSock2.h>
 // ReSharper disable once CppWrongIncludesOrder
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
// clang-format on

// ============================================================
// PcapInfo.h — 网络词汇底座（自下而上）+ 数采设备信息 / 枚举 / 连接参数
//
// 层级自下而上（2026-07-11 用户裁"把这些层级都从下到上写好"）：
//   ① 字面量值对象 MAC / IPv4 —— 不变量进构造期（MAC 恒 6 字节，SO3 判例）：解析/格式化/
//      判空的**唯一实现点**，原 PcapProtocol::formatIPv4 与 ParamForLineEdit 侧 parse/format/
//      validate 双版本全部收编于此；
//   ② 分层信封 EtherHeader / ArpBody / IPv4Header / UdpHeader —— 每层一个平凡值 struct
//      （字段 + read/write + 本层校验和），包 = 组合顺序（**组合非继承**：分层是"装着一种"
//      不是"是一种"，信封套信封；运行期类型 = 字段驱动分派，EtherType/protocol/port 即数据
//      自带的类型标签——feed 的 switch 就是分派点，无虚函数无基类）；
//   ③ NetworkInterfaceInfo + availableInterfaces —— UI 组合框的轻量入口（单独住本文件的
//      原因不变：UI 不该为一个数据结构拖进 Session/Handle/Device 整套栈）；
//   ④ PcapParams —— 连接前知识（UI 填 → Session 持 → 协议按次借），字段即①的值对象。
// ============================================================

// ------------------------------------------------------------
// MAC —— 链路层地址值对象（不变量：恒 6 字节，构造期保证——"处处检查"升格为类型性质）
// ------------------------------------------------------------
class MAC
{
public:
    MAC() = default; // 全零 = 未配置占位（线上非法值兼作哨兵）

    // 帧内读（调用方过长度关卡后递入）。
    [[nodiscard]] static MAC fromRaw(const unsigned char *p)
    {
        MAC m;
        std::memcpy(m.b_.data(), p, 6);
        return m;
    }

    [[nodiscard]] static MAC broadcast()
    {
        MAC m;
        m.b_.fill(0xFF);
        return m;
    }

    // 书写形解析（"AA-BB-CC-DD-EE-FF" / "AA:BB:CC:DD:EE:FF"）：UI/配置侧唯一入口。
    [[nodiscard]] static MAC fromString(const QString &str, bool &ok)
    {
        QString cleaned = str;
        cleaned.remove(QLatin1Char(':'));
        cleaned.remove(QLatin1Char('-'));
        static const QRegularExpression hexRe(QStringLiteral("^[0-9A-Fa-f]{12}$"));
        ok = hexRe.match(cleaned).hasMatch();
        if (!ok)
            return {};
        MAC m;
        for (int i = 0; i < 6; ++i)
            m.b_[i] = static_cast<unsigned char>(QStringView(cleaned).mid(2 * i, 2).toUInt(nullptr, 16));
        return m;
    }

    [[nodiscard]] static MAC fromString(const QString &str)
    {
        bool ok = false;
        return fromString(str, ok);
    }

    [[nodiscard]] QString toString() const
    {
        return QString::asprintf("%02X-%02X-%02X-%02X-%02X-%02X", b_[0], b_[1], b_[2], b_[3], b_[4], b_[5]);
    }

    [[nodiscard]] bool isNull() const { return b_ == std::array<unsigned char, 6>{}; } // 全零判定唯一实现

    void writeTo(unsigned char *p) const { std::memcpy(p, b_.data(), 6); } // 写帧

    friend bool operator==(const MAC &, const MAC &) = default;

private:
    std::array<unsigned char, 6> b_{};
};

// ------------------------------------------------------------
// IPv4 —— 网络层地址值对象（内部主机序 quint32；toString 即原 formatIPv4 的唯一遗产）
// ------------------------------------------------------------
class IPv4
{
public:
    constexpr IPv4() = default; // 0.0.0.0 = 未设
    explicit constexpr IPv4(const quint32 host) : v_(host) {}

    // 点分十进制解析（UI/配置侧唯一入口）。
    [[nodiscard]] static IPv4 fromString(const QString &str, bool &ok)
    {
        const QStringList parts = str.split(QLatin1Char('.'));
        ok = false;
        if (parts.size() != 4)
            return {};
        quint32 result = 0;
        for (const QString &part : parts)
        {
            bool segOk = false;
            const uint seg = part.toUInt(&segOk);
            if (!segOk || seg > 255)
                return {};
            result = result << 8 | seg;
        }
        ok = true;
        return IPv4(result);
    }

    [[nodiscard]] static IPv4 fromString(const QString &str)
    {
        bool ok = false;
        return fromString(str, ok);
    }

    [[nodiscard]] QString toString() const
    {
        return QString::asprintf("%u.%u.%u.%u", v_ >> 24 & 0xFF, v_ >> 16 & 0xFF, v_ >> 8 & 0xFF, v_ & 0xFF);
    }

    [[nodiscard]] constexpr quint32 value() const { return v_; }
    [[nodiscard]] constexpr bool isNull() const { return v_ == 0; }

    friend constexpr bool operator==(const IPv4 &, const IPv4 &) = default;

private:
    quint32 v_ = 0; // 主机序
};

// ------------------------------------------------------------
// EtherHeader —— 链路层信封（14B：dst/src MAC + EtherType）
// ------------------------------------------------------------
struct EtherHeader
{
    static constexpr int Size = 14;
    static constexpr quint16 TypeIPv4 = 0x0800;
    static constexpr quint16 TypeARP  = 0x0806;

    MAC dst;
    MAC src;
    quint16 type = 0;

    [[nodiscard]] static EtherHeader read(const unsigned char *p)
    {
        return {MAC::fromRaw(p), MAC::fromRaw(p + 6), qFromBigEndian<quint16>(p + 12)};
    }

    void write(unsigned char *p) const
    {
        dst.writeTo(p);
        src.writeTo(p + 6);
        qToBigEndian<quint16>(type, p + 12);
    }
};

// ------------------------------------------------------------
// ArpBody —— ARP 报文体（28B，紧随以太头）：HTYPE/PTYPE/HLEN/PLEN 固定为"以太+IPv4"
// 烤在 write；read 取 op + 四元组（本工程消费的全部字段）。
// ------------------------------------------------------------
struct ArpBody
{
    static constexpr int Size = 28;
    static constexpr quint16 OpRequest = 0x0001;
    static constexpr quint16 OpReply   = 0x0002;

    quint16 op = 0;
    MAC senderMAC;
    IPv4 senderIP;
    MAC targetMAC;
    IPv4 targetIP;

    [[nodiscard]] static ArpBody read(const unsigned char *p)
    {
        return {qFromBigEndian<quint16>(p + 6), MAC::fromRaw(p + 8), IPv4(qFromBigEndian<quint32>(p + 14)),
                MAC::fromRaw(p + 18), IPv4(qFromBigEndian<quint32>(p + 24))};
    }

    void write(unsigned char *p) const
    {
        static constexpr unsigned char kFixed[] = {0x00, 0x01, 0x08, 0x00, 0x06, 0x04}; // HTYPE=以太 PTYPE=IPv4 HLEN=6 PLEN=4
        std::memcpy(p, kFixed, sizeof kFixed);
        qToBigEndian<quint16>(op, p + 6);
        senderMAC.writeTo(p + 8);
        qToBigEndian<quint32>(senderIP.value(), p + 14);
        targetMAC.writeTo(p + 18);
        qToBigEndian<quint32>(targetIP.value(), p + 24);
    }
};

// ------------------------------------------------------------
// IPv4Header —— 网络层信封（20B 无选项）：版本/IHL/TOS/ID/DF/TTL 固定值烤在 write，
// 首部校验和（RFC 791 反码和）归本层、写完现算。
// ------------------------------------------------------------
struct IPv4Header
{
    static constexpr int Size = 20;
    static constexpr quint8 ProtoUDP = 0x11;

    quint16 totalLen = 0; // 本层 + 载荷（含 UDP 头）
    quint8 protocol = ProtoUDP;
    IPv4 src;
    IPv4 dst;

    void write(unsigned char *p) const
    {
        static constexpr unsigned char kFixed[] = {0x45, 0x00, 0, 0, 0x00, 0x01,
                                                   0x40, 0x00, 0x40, 0,    0, 0}; // 版本/IHL TOS [总长] ID DF TTL=64 [协议] [校验和]
        std::memcpy(p, kFixed, sizeof kFixed);
        qToBigEndian<quint16>(totalLen, p + 2);
        p[9] = protocol;
        qToBigEndian<quint32>(src.value(), p + 12);
        qToBigEndian<quint32>(dst.value(), p + 16);
        qToBigEndian<quint16>(checksum(p), p + 10); // 最后算：此时长度/地址已就位、校验和字段为 0
    }

    [[nodiscard]] static quint16 checksum(const unsigned char *header)
    {
        quint32 sum = 0;
        for (int i = 0; i < Size; i += 2)
            sum += static_cast<quint16>(header[i]) << 8 | header[i + 1];
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }
};

// ------------------------------------------------------------
// UdpHeader —— 传输层信封（8B）：校验和覆盖伪首部 + 本层 + 载荷（RFC 768），故 write 前
// **载荷必须已落位**（紧随本层之后）；伪首部字段从外层 IPv4Header 借。
// ------------------------------------------------------------
struct UdpHeader
{
    static constexpr int Size = 8;

    quint16 srcPort = 0;
    quint16 dstPort = 0;
    quint16 len = 0; // 本层 + 载荷

    [[nodiscard]] static UdpHeader read(const unsigned char *p)
    {
        return {qFromBigEndian<quint16>(p), qFromBigEndian<quint16>(p + 2), qFromBigEndian<quint16>(p + 4)};
    }

    void write(unsigned char *p, const IPv4Header &ip) const
    {
        qToBigEndian<quint16>(srcPort, p);
        qToBigEndian<quint16>(dstPort, p + 2);
        qToBigEndian<quint16>(len, p + 4);
        p[6] = p[7] = 0;
        qToBigEndian<quint16>(checksum(p, ip), p + 6);
    }

    [[nodiscard]] quint16 checksum(const unsigned char *p, const IPv4Header &ip) const
    {
        quint32 sum = 0;
        sum += ip.src.value() >> 16;
        sum += ip.src.value() & 0xFFFF;
        sum += ip.dst.value() >> 16;
        sum += ip.dst.value() & 0xFFFF;
        sum += ip.protocol;
        sum += len;
        for (int i = 0; i < len - 1; i += 2)
            sum += static_cast<quint16>(p[i]) << 8 | p[i + 1];
        if (len & 1)
            sum += static_cast<quint16>(p[len - 1]) << 8; // 奇数长补零字节
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }
};

// ------------------------------------------------------------
// NetworkInterfaceInfo —— 网卡设备信息（pcapDeviceName 为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
struct NetworkInterfaceInfo
{
    QString friendlyName;
    QString description;
    QString pcapDeviceName;
    MAC macAddress;

    bool operator==(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName == ifaceInfo.pcapDeviceName; }
    bool operator!=(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName != ifaceInfo.pcapDeviceName; };
};

// ------------------------------------------------------------
// PcapParams —— 数采连接参数（UI 填、Session 构造期持有、协议封帧/应答按次借）
// ------------------------------------------------------------
struct PcapParams
{
    NetworkInterfaceInfo ifaceInfo;
    IPv4 hostIPv4;
    quint16 hostPort = 0;
    MAC deviceMAC; // 设备 MAC 静态表项（UI 配置，**不再强制**——isNull=未配置）：不答 ARP 的设备
                   // （采集卡）必填真 MAC；答 ARP 的设备可占位空着，靠连接期探测 + RX 学习自动
                   // 补全（学习项压配置，生效序见 PcapProtocol::effectiveMAC）
    IPv4 deviceIPv4;
    quint16 devicePort = 0;

    bool operator==(const PcapParams &o) const
    {
        return ifaceInfo == o.ifaceInfo && hostIPv4 == o.hostIPv4 && hostPort == o.hostPort && deviceMAC == o.deviceMAC && deviceIPv4 == o.deviceIPv4 && devicePort == o.devicePort;
    }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }
};

namespace PcapInfo
{
    // 设备枚举：GetAdaptersAddresses 列网卡，仅收以太网/Wi-Fi（Npcap managed mode 下两者帧格式
    // 统一为伪以太网帧）且 MAC 六字节者。
    [[nodiscard]] inline QList<NetworkInterfaceInfo> availableInterfaces()
    {
        QList<NetworkInterfaceInfo> infos;
        ULONG bufferSize = 0;
        if (GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, nullptr, &bufferSize) != ERROR_BUFFER_OVERFLOW)
            return infos;
        for (;;)
        {
            const std::unique_ptr<BYTE[]> buffer(new BYTE[bufferSize]);
            auto *allAdapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.get());
            const ULONG result = GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, allAdapters, &bufferSize);
            if (result == ERROR_NO_DATA)
                return infos;
            if (result == ERROR_BUFFER_OVERFLOW)
                continue;
            if (result != NO_ERROR)
                return infos;
            for (const auto *adapter = allAdapters; adapter != nullptr; adapter = adapter->Next)
            {
                if (adapter->IfType != IF_TYPE_ETHERNET_CSMACD && adapter->IfType != IF_TYPE_IEEE80211)
                    continue;
                if (adapter->PhysicalAddressLength != 6)
                    continue;
                NetworkInterfaceInfo info;
                info.friendlyName = QString::fromWCharArray(adapter->FriendlyName);
                info.description = QString::fromWCharArray(adapter->Description);
                info.pcapDeviceName = QStringLiteral("\\Device\\NPF_") + QString::fromLatin1(adapter->AdapterName);
                info.macAddress = MAC::fromRaw(adapter->PhysicalAddress);
                infos.append(info);
            }
            break;
        }
        return infos;
    }
}
