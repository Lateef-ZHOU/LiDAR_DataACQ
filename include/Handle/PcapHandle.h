#pragma once
#include <memory>
#include <pcap.h>
#include "Handle/HandleBase.h"  // HandleBase / DataCallback
#include "Params/ListForComboBox.h"   // NetworkInterfaceInfo
#include "Params/ParamForLineEdit.h"  // IPv4ParamForLineEdit / IntParamForLineEdit
#include "Protocol/DAQNet.h" // DAQNet 协议处理器（RX feed + 出向 buildUDPPacket）；含 Verdict / Processed

// ============================================================
// PcapHandle 文件 — 数采 的句柄（Param + Handle，Session 已并入）
//
//   DAQParams（参数） + PcapHandle（QThread 句柄，直接持 pcap_t* + DAQNet 处理器）
//
// 从前独立的 PcapSession（持 pcap_t*）已并入本 Handle：EtherType 分派 / ARP 自答早被 DAQNet 处理器抽走，
// Session 只剩「持句柄 + 薄收发」，遂并入。pcap_t* 非 QObject、无线程亲和；pcap_loop 同步阻塞 worker，
// pcap_sendpacket 与之并发安全（故 doSend 主线程直发、不 marshal）。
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
// PcapHandle — pcap 异步封装（含收发与协议处理）
//
// 直接持 pcap_t* + DAQNet 处理器。onPacket 静态回调把完整以太帧原样交给 proto_，按裁决 switch：
// Accept 上抛 / Reject 经 replyARP 回送 / Drop 忽略——Handle 是哑泵，不碰 DAQNet 语义。
// ============================================================
class PcapHandle : public HandleBase<DAQParams>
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
    // [worker] 开 pcap + 编译 BPF + 按 params 建 DAQNet 处理器（需本机 MAC/IP）。实现见类外。
    bool doConnect(const DAQParams &params) override;

    // [worker] pcap_loop 同步阻塞收包；this 伪装为 user 传入，onPacket 回译。-2(PCAP_ERROR_BREAK)=clean。
    bool doLoop() override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        statusBar_.setDAQNetworkStatus(params_.ifaceInfo.friendlyName, IPv4ParamForLineEdit::format(params_.hostIPv4),
                                       IntParamForLineEdit::format(params_.hostPort), IPv4ParamForLineEdit::format(params_.deviceIPv4),
                                       IntParamForLineEdit::format(params_.devicePort));
        const int ret = pcap_loop(handle_, -1, onPacket, reinterpret_cast<u_char *>(this));
        statusBar_.resetDAQNetworkStatus();
        return ret == -2;
    }

    void doDisconnect() override
    {
        if (handle_)
        {
            pcap_close(handle_);
            handle_ = nullptr;
        }
        proto_.reset();
    }
    void doBreakLoop() override
    {
        if (handle_)
            pcap_breakloop(handle_);
    }

    // [主] 命令 payload → DAQNet 封成 UDP 以太帧上线（pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal）。
    [[nodiscard]] bool doSend(const QByteArray &data) const override
    {
        return putOnWire(DAQNet::buildUDPPacket(params_.ifaceInfo.macAddress, params_.ifaceInfo.macAddress,
                                                params_.hostIPv4, params_.deviceIPv4, params_.hostPort,
                                                params_.devicePort, data));
    }

    [[nodiscard]] bool isConnected() const override { return handle_ != nullptr; }

    // 上线原语：把一段完整以太帧交给 pcap_sendpacket。doSend / replyARP 共用。
    bool putOnWire(const QByteArray &frame) const
    {
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(frame.constData()),
                               static_cast<int>(frame.size())) == 0;
    }

    // Reject 裁决的消费者：把 proto_ **造好的** ARP 应答包直发线上（data 是完整以太帧，非原始收包）。
    bool replyARP(const QByteArray &arp) const { return putOnWire(arp); }

    // [worker] pcap_loop 回调签名适配 → 委托 onFrame（pcap 已交付完整以太帧）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        auto *self = reinterpret_cast<PcapHandle *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        self->onFrame(packet, static_cast<int>(pkthdr->caplen));
    }

    // [worker] 完整以太帧**原样**喂 proto_ → 按裁决 switch。实现见类外。
    void onFrame(const unsigned char *packet, const int caplen);

    pcap_t *handle_ = nullptr;      // [worker 建/用；主 doSend 并发发包（pcap 允许）]
    std::unique_ptr<DAQNet> proto_; // [worker] doConnect 时按 params 建（DAQNet 需本机 MAC/IP，无默认构造）
};

// ============================================================
// PcapHandle — inline 实现
// ============================================================

inline bool PcapHandle::doConnect(const DAQParams &params)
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
    proto_ = std::make_unique<DAQNet>(params.ifaceInfo.macAddress, params.hostIPv4); // 本机 MAC/IP 供 ARP 应答
    return true;
}

// [worker] 完整以太帧原样喂 proto_，拿回裁决后干净 switch：
//   · Accept（IPv4）：proto_ 已剥头，payload 上抛（onDataCallback_ → Device 状态机）；
//   · Reject（ARP） ：proto_ 已造好应答帧 → replyARP 直发线上；
//   · Drop          ：忽略。
// fromRawData 零拷贝把 pcap 缓冲包成 QByteArray；同步处理期间缓冲有效。
inline void PcapHandle::onFrame(const unsigned char *packet, const int caplen)
{
    const Processed r = proto_->feed(QByteArray::fromRawData(reinterpret_cast<const char *>(packet), caplen));
    switch (r.verdict)
    {
    case Verdict::Accept:
        if (onDataCallback_)
            onDataCallback_(r.data);
        break;
    case Verdict::Reject:
        replyARP(r.data);
        break;
    case Verdict::Drop:
        break;
    }
}
