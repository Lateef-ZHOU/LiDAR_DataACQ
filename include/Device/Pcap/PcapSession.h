#pragma once
#include <memory>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/SessionBase.h" // SessionBase / DataCallback
#include "Protocol/DAQNet.h" // DAQNet 协议处理器（RX feed + 出向 buildUDPPacket + formatIPv4）；含 Verdict / Processed

// Windows 网卡枚举（availableInterfaces 用；顺序敏感）
// clang-format off  --  顺序敏感：WinSock2.h 必须在 Windows.h 之前
#include <WinSock2.h>
 // ReSharper disable once CppWrongIncludesOrder
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
// clang-format on

// ============================================================
// PcapSession 文件 — 数采 的会话层（Info + Param + Session）
//
// pcap_loop 本就是同步阻塞——与 SerialSession（libserialport）/SleepSession（cv）三会话模型对称。
// 设备枚举（availableInterfaces）是会话域知识，收在本层；UI 组合框从下往上取。
// ============================================================

// ------------------------------------------------------------
// NetworkInterfaceInfo —— 网卡设备信息（pcapDeviceName 为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
struct NetworkInterfaceInfo
{
    QString friendlyName;
    QString description;
    QString pcapDeviceName;
    QByteArray macAddress;

    bool operator==(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName == ifaceInfo.pcapDeviceName; }
    bool operator!=(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName != ifaceInfo.pcapDeviceName; };
};

// ============================================================
// DAQParams — 数采参数
// ============================================================
struct DAQParams
{
    NetworkInterfaceInfo ifaceInfo;
    quint32 hostIPv4 = 0;
    quint16 hostPort = 0;
    quint32 deviceIPv4 = 0;
    quint16 devicePort = 0;

    bool operator==(const DAQParams &o) const
    {
        return ifaceInfo == o.ifaceInfo && hostIPv4 == o.hostIPv4 && hostPort == o.hostPort && deviceIPv4 == o.deviceIPv4 && devicePort == o.devicePort;
    }
    bool operator!=(const DAQParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapSession — 数采会话（Session<自身, DAQParams, DAQNet>；RAII：create 即开 pcap + 编 BPF，析构即关）
//
// pcap_t 是 C 不透明结构体，无法继承，由析构做 pcap_close。DAQNet 处理器 / ParamType / create 工厂 /
// onFrame 分派全由 Session 模板层携带（DAQNet 造 ARP 应答需本机 MAC/IP——ctor 变参转发注入）。
// loop 里 pcap_loop 阻塞收包；onPacket 回译 this 后把完整以太帧**原样**交 onFrame：
// IPv4→Accept 上抛、ARP→Reject（onFrame 直接 send 回送应答帧）、其余→Drop。
// ============================================================
class PcapSession final : public Session<PcapSession, DAQParams, DAQNet>
{
public:

    // 设备枚举（会话域知识，对仗 SerialSession::availablePorts）：GetAdaptersAddresses 列网卡，
    // 仅收以太网/Wi-Fi（Npcap managed mode 下两者帧格式统一为伪以太网帧）且 MAC 六字节者。
    [[nodiscard]] static QList<NetworkInterfaceInfo> availableInterfaces()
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
                info.macAddress = QByteArray(reinterpret_cast<const char *>(adapter->PhysicalAddress), 6);
                infos.append(info);
            }
            break;
        }
        return infos;
    }

    // 析构 = 唯一清理点（create 工厂骨架在 Session 模板层）。
    ~PcapSession() override
    {
        if (handle_)
            pcap_close(handle_);
    }

private:
    friend Session; // 授权模板层工厂（create）触达私有 ctor / open

    // [worker] 阻塞收循环。pcap_breakloop 打断 → 返 -2（PCAP_ERROR_BREAK）= clean；其余负值 = I/O 错 → 重连。
    [[nodiscard]] bool doLoop() override
    {
        return pcap_loop(handle_, -1, onPacket, reinterpret_cast<u_char *>(this)) == -2;
    }

    // [任意线程] pcap 自带的外部打断原语。
    void doBreakLoop() override { pcap_breakloop(handle_); }

    // [任意线程] 一帧**原样**上线（命令下发 / ARP 应答共用原语）。
    //   pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal。ARP 应答本就是完整以太帧；
    //   命令 payload 的 UDP 封帧（payload→完整帧）待 DAQ 命令实现时由 DAQNet 出向路径接入
    //  （现 buildCommand 为空，无命令下发）。
    bool doSend(const QByteArray &data) override
    {
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

    // 轻构造（不碰硬件）：变参尾巴把本机 MAC/IP 转发给 DAQNet 处理器（ARP 应答用）；真连接在 open。
    PcapSession(const DAQParams &params, DataCallback onData)
        : Session(std::move(onData), params.ifaceInfo.macAddress, params.hostIPv4) {}

    // 真连接：开 pcap 句柄 + 编译 BPF 过滤器。实现见类外。
    [[nodiscard]] bool open(const DAQParams &params);

    // [worker] pcap_loop 回调签名适配：完整以太帧零拷贝包成 QByteArray → 交 onFrame。
    //   fromRawData 视图指向 pcap 缓冲；同步处理期间有效（DAQNet 上抛前该深拷的都深拷）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        auto *self = reinterpret_cast<PcapSession *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        self->onFrame(QByteArray::fromRawData(reinterpret_cast<const char *>(packet),
                                              static_cast<int>(pkthdr->caplen)));
    }

    pcap_t *handle_ = nullptr; // RAII：本会话独占，析构关闭
};

// ============================================================
// PcapSession — inline 实现
// ============================================================

inline bool PcapSession::open(const DAQParams &params)
{
    char errbuf[PCAP_ERRBUF_SIZE];
    handle_ = pcap_open_live(params.ifaceInfo.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!handle_)
        return false;

    // BPF 过滤串：IP 文本由 DAQNet::formatIPv4 给（协议文本知识归协议层），端口纯数字。
    const QString filterStr = QStringLiteral(
                                  "(arp dst host %1 and arp[6:2] = 1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
                                  .arg(DAQNet::formatIPv4(params.hostIPv4), QString::number(params.hostPort),
                                       DAQNet::formatIPv4(params.deviceIPv4), QString::number(params.devicePort));

    bpf_program fcode{};
    if (pcap_compile(handle_, &fcode, filterStr.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
    {
        pcap_close(handle_);
        handle_ = nullptr;
        return false;
    }
    if (pcap_setfilter(handle_, &fcode) < 0)
    {
        pcap_freecode(&fcode);
        pcap_close(handle_);
        handle_ = nullptr;
        return false;
    }
    pcap_freecode(&fcode);
    return true;
}
