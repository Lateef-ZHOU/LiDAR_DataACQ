#pragma once
#include <memory>
#include <pcap.h>
#include "Handle/HandleBase.h"  // HandleBase / DataCallback
#include "Params/ListForComboBox.h"   // NetworkInterfaceInfo
#include "Params/ParamForLineEdit.h"  // IPv4ParamForLineEdit / IntParamForLineEdit
#include "Protocol/DAQNet.h"

// ============================================================
// PcapHandle 文件 — 数采 的句柄栈（Param + Session + Handle）
//
//   DAQParams（参数） + PcapSession（pcap_t* 同步阻塞会话）
//     → PcapHandle（QThread 句柄，pcap_loop 阻塞模型由 QThread 抹平）
//
// 与 SerialSession（事件驱动）形态完全不同——pcap_loop 是同步阻塞的；两者
// 经各自 Handle 封装后才在 doConnect/doLoop/doSend 接口上对齐。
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
// PcapSession — 数采会话，持有原始 pcap_t*
//
// pcap_t 是 C 不透明结构体，无法继承，由析构函数做 pcap_close。
// 与 SerialSession 不同：pcap_loop 是同步阻塞的，而 QSerialPort
// 是事件驱动的。这一差异由上层 HandleBase 子类通过 QThread 抹平。
// startLoop 内部将 this 伪装为 user 传入 pcap_loop，静态函数
// onPacket 回译后完成 EtherType 解析并回调。
// ============================================================
class PcapSession
{
    Q_DISABLE_COPY(PcapSession)

public:
    static std::unique_ptr<PcapSession> createSession(const DAQParams &params)
    {
        auto s = std::unique_ptr<PcapSession>(new PcapSession(params));
        if (!s->connectToDevice())
            return nullptr;
        return s;
    }

    ~PcapSession()
    {
        if (handle_)
            pcap_close(handle_);
    }

    [[nodiscard]] const DAQParams &params() const { return params_; }

    void breakLoop() const
    {
        if (!handle_)
            return;
        pcap_breakloop(handle_);
    }

    bool rawSend(const QByteArray &data) const
    {
        const auto pkt = DAQNet::buildUDPPacket(params_.ifaceInfo.macAddress, params_.ifaceInfo.macAddress,
                                                params_.hostIPv4, params_.deviceIPv4, params_.hostPort,
                                                params_.devicePort, data);
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(pkt.constData()),
                               static_cast<int>(pkt.size())) == 0;
    }

    // 启动阻塞循环，回调收到 IPv4 数据包 payload（fromRawData 零拷贝）
    int startLoop(DataCallback callback, void *user)
    {
        callback_ = callback;
        user_ = user;
        return pcap_loop(handle_, -1, onPacket, reinterpret_cast<u_char *>(this));
    }

private:
    explicit PcapSession(const DAQParams &params) : params_(params) {}

    // 打开 pcap 句柄 + 编译 BPF 过滤器。实现见类外。
    bool connectToDevice();

    // [1] 平台 I/O 入口：pcap_loop 回调签名适配 → 委托 onFrame
    //     pcap 已交付完整以太网帧，无需 [byte→frame] 这一步。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        auto *self = reinterpret_cast<PcapSession *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        self->onFrame(packet, static_cast<int>(pkthdr->caplen));
    }

    // [2] 协议 dispatch 中心：完整帧 → 类型分派。实现见类外。
    void onFrame(const unsigned char *packet, const int caplen);

    void replayARP(const QByteArray &dstMAC, const quint32 dstIPv4) const
    {
        const auto arp = DAQNet::buildARPPacket(params_.ifaceInfo.macAddress, dstMAC, params_.hostIPv4, dstIPv4);
        pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(arp.constData()), static_cast<int>(arp.size()));
    }

    const DAQParams params_;
    pcap_t *handle_ = nullptr;
    DataCallback callback_ = nullptr;
    void *user_ = nullptr;
};

// ============================================================
// PcapSession — inline 实现
// ============================================================

inline bool PcapSession::connectToDevice()
{
    char errbuf[PCAP_ERRBUF_SIZE];
    handle_ = pcap_open_live(params_.ifaceInfo.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!handle_)
        return false;

    const QString filterStr = QStringLiteral(
                                  "(arp dst host %1 and arp[6:2] = 1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
                                  .arg(IPv4ParamForLineEdit::format(params_.hostIPv4), IntParamForLineEdit::format(params_.hostPort),
                                       IPv4ParamForLineEdit::format(params_.deviceIPv4), IntParamForLineEdit::format(params_.devicePort));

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

// [2] 协议 dispatch 中心：完整帧 → 类型分派
//     · IPv4: 剥头后 [3] 上传
//     · ARP : 本地状态自决，立即回复，不上传
//     · 其他: 丢弃
inline void PcapSession::onFrame(const unsigned char *packet, const int caplen)
{
    switch (DAQNet::readEtherType(packet))
    {
    // fromRawData 零拷贝引用 pcap 缓冲区，回调同步返回前缓冲有效
    case DAQNet::EtherTypeIPv4:
        // [3] 上传给 Handle
        callback_(user_, QByteArray::fromRawData(
                             reinterpret_cast<const char *>(packet + DAQNet::IPv4UDPPayloadOffset),
                             caplen - DAQNet::IPv4UDPPayloadOffset));
        break;
    case DAQNet::EtherTypeARP:
    {
        // 自决：用 params_ 内的本机 MAC/IP 立即回复，无需上传
        const auto sender = DAQNet::extractARPSender(packet);
        replayARP(sender.mac, sender.ipv4);
        break;
    }
    default:
        break;
    }
}

// ============================================================
// PcapHandle — pcap 异步封装
// ============================================================
class PcapHandle : public HandleBase<PcapSession, DAQParams>
{
    Q_OBJECT

public:
    explicit PcapHandle(const AppStatusBar &statusBar,
                        DataCallback onData, void *onDataUser)
        : HandleBase(statusBar, onData, onDataUser)
    {
    }

    ~PcapHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged(bool connected) override;

protected:
    bool doLoop(const std::unique_ptr<PcapSession> &s) override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        const DAQParams &p = params(s);
        statusBar_.setDAQNetworkStatus(p.ifaceInfo.friendlyName, IPv4ParamForLineEdit::format(p.hostIPv4), IntParamForLineEdit::format(p.hostPort),
                                       IPv4ParamForLineEdit::format(p.deviceIPv4), IntParamForLineEdit::format(p.devicePort));

        const int ret = s->startLoop(onDataCallback_, onDataUser_);
        statusBar_.resetDAQNetworkStatus();
        return ret == -2; // PCAP_ERROR_BREAK
    }

    void doDisconnect(std::unique_ptr<PcapSession>) override {}
    void doBreakLoop(const std::unique_ptr<PcapSession> &s) override { s->breakLoop(); }

private:
    std::unique_ptr<PcapSession> doConnect(const DAQParams &params) override
    {
        return PcapSession::createSession(params);
    }

    DAQParams params(const std::unique_ptr<PcapSession> &session) const override { return session->params(); }

    bool doSend(const std::unique_ptr<PcapSession> &session, const QByteArray &data) const override
    {
        return session->rawSend(data);
    }
};
