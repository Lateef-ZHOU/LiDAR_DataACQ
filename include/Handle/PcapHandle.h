#pragma once
#include <memory>
#include <pcap.h>
#include "Handle/HandleBase.h" // SessionBase / HandleBase / DataCallback
#include "Params/ListForComboBox.h"   // NetworkInterfaceInfo
#include "Params/ParamForLineEdit.h"  // IPv4ParamForLineEdit / IntParamForLineEdit
#include "Protocol/DAQNet.h" // DAQNet 协议处理器（RX feed + 出向 buildUDPPacket）；含 Verdict / Processed

// ============================================================
// PcapHandle 文件 — 数采 的句柄栈（Param + Session + Handle）
//
//   DAQParams（参数） + PcapSession（pcap_t* 同步阻塞会话，RAII）
//     → PcapHandle（HandleBase<PcapSession>，薄：虚信号 + 状态栏装饰）
//
// pcap_loop 本就是同步阻塞——弃 QSerialPort 改 libserialport 后三会话模型对称，
// 本文件回到最自然的形态：会话纯粹是「pcap 连接 + 收发原语 + 协议处理」。
// ============================================================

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
// PcapSession — 数采会话（RAII：create 即开 pcap + 编 BPF，析构即关；同步阻塞）
//
// pcap_t 是 C 不透明结构体，无法继承，由析构做 pcap_close。持 DAQNet 处理器（造 ARP 应答需
// 本机 MAC/IP，create 时从参数注入）。loop 里 pcap_loop 阻塞收包；onPacket 回译 this 后把完整
// 以太帧**原样**交基类 onFrame（喂 proto_ → 裁决分派）：IPv4→Accept 上抛、ARP→Reject（onFrame
// 直接 send 回送应答帧）、其余→Drop。
// ============================================================
class PcapSession final : public SessionBase
{
public:
    using ParamType = DAQParams;

    static std::unique_ptr<PcapSession> create(const DAQParams &params, DataCallback onData)
    {
        auto s = std::unique_ptr<PcapSession>(new PcapSession(params, std::move(onData)));
        if (!s->open(params))
            return nullptr;
        return s;
    }

    ~PcapSession() override
    {
        if (handle_)
            pcap_close(handle_);
    }

    // [worker] 阻塞收循环。pcap_breakloop 打断 → 返 -2（PCAP_ERROR_BREAK）= clean；其余负值 = I/O 错 → 重连。
    [[nodiscard]] bool loop() override
    {
        return pcap_loop(handle_, -1, onPacket, reinterpret_cast<u_char *>(this)) == -2;
    }

    // [任意线程] pcap 自带的外部打断原语。
    void breakLoop() override { pcap_breakloop(handle_); }

    // [任意线程] 一帧**原样**上线（命令下发 / ARP 应答共用出口）。
    //   pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal。ARP 应答本就是完整以太帧；
    //   命令 payload 的 UDP 封帧（payload→完整帧）待 DAQ 命令实现时由 DAQNet 出向路径接入
    //  （现 buildCommand 为空，无命令下发）。
    bool send(const QByteArray &data) override
    {
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

private:
    PcapSession(const DAQParams &params, DataCallback onData)
        : SessionBase(std::move(onData)), proto_(params.ifaceInfo.macAddress, params.hostIPv4) {}

    // 开 pcap 句柄 + 编译 BPF 过滤器。实现见类外。
    bool open(const DAQParams &params);

    // [worker] pcap_loop 回调签名适配：完整以太帧零拷贝包成 QByteArray → 交基类 onFrame。
    //   fromRawData 视图指向 pcap 缓冲；同步处理期间有效（PelcoD/DAQNet 上抛前该深拷的都深拷）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        auto *self = reinterpret_cast<PcapSession *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        self->onFrame(self->proto_, QByteArray::fromRawData(reinterpret_cast<const char *>(packet),
                                                            static_cast<int>(pkthdr->caplen)));
    }

    pcap_t *handle_ = nullptr; // RAII：本会话独占，析构关闭
    DAQNet proto_;             // DAQNet 处理器（本机 MAC/IP 供 ARP 应答）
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

    const QString filterStr = QStringLiteral(
                                  "(arp dst host %1 and arp[6:2] = 1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
                                  .arg(IPv4ParamForLineEdit::format(params.hostIPv4), IntParamForLineEdit::format(params.hostPort),
                                       IPv4ParamForLineEdit::format(params.deviceIPv4), IntParamForLineEdit::format(params.devicePort));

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

// ============================================================
// PcapHandle — 薄句柄：HandleBase<PcapSession> + 虚信号 + 状态栏装饰
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
    Q_OBJECT

public:
    explicit PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
    }

    ~PcapHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged(bool connected) override;

private:
    void onSessionUp() override
    {
        statusBar_.setDAQNetworkStatus(params_.ifaceInfo.friendlyName, IPv4ParamForLineEdit::format(params_.hostIPv4),
                                       IntParamForLineEdit::format(params_.hostPort), IPv4ParamForLineEdit::format(params_.deviceIPv4),
                                       IntParamForLineEdit::format(params_.devicePort));
    }
    void onSessionDown() override { statusBar_.resetDAQNetworkStatus(); }
};
