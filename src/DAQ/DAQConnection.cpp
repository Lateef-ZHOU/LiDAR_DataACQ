#include "DAQConnection.h"
#include <QtEndian>
#include "DAQStaticToolkit.h"
#include "Params/ParamForLineEdit.h"

DAQConnection::DAQConnection(const AppStatusBar &appStatus, QObject *parent) : QThread(parent), appStatus_(appStatus) {
    connect(this, &DAQConnection::connectionError, this, &DAQConnection::disconnectFromDevice);
}

DAQConnection::~DAQConnection() { disconnectFromDevice(); }

bool DAQConnection::connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 hostIPv4,
                                    const quint16 hostPort, const quint32 deviceIPv4, const quint16 devicePort) {
    if (!openIface(ifaceInfo, hostIPv4, hostPort, deviceIPv4, devicePort)) return false;
    appStatus_.setDAQNetworkStatus(ifaceInfo.friendlyName, IPv4ParamForLineEdit::format(hostIPv4),
                                   IntParamForLineEdit::format(hostPort), IPv4ParamForLineEdit::format(deviceIPv4),
                                   IntParamForLineEdit::format(devicePort));
    appStatus_.showMessage("网络设备连接成功");
    return true;
}

void DAQConnection::disconnectFromDevice() {
    closeIface();
    appStatus_.resetDAQNetworkStatus();
    appStatus_.showMessage("网络设备已断开");
}

bool DAQConnection::rawSend(const QByteArray &payload) const {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接，无法发送");
        return false;
    }
    if (!DAQStaticToolkit::sendUDPPacket(pcapHandle_, cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
                                         cachedHostIPv4_, cachedDeviceIPv4_, cachedHostPort_, cachedDevicePort_,
                                         payload)) {
        appStatus_.showMessage("网络发送失败");
        return false;
    }
    return true;
}

// ── QThread::run ─────────────────────────────────────────────
void DAQConnection::run() {
    if (pcap_loop(pcapHandle_, -1, pcapCallback, reinterpret_cast<u_char *>(this)) != -2) {
        emit connectionError();
        appStatus_.showMessage("网络设备异常断开");
    }
    emit connectionLost();
}

void DAQConnection::stop() {
    if (!isRunning()) return;
    pcap_breakloop(pcapHandle_);
    wait();
}

// ── 内部：打开 / 关闭网卡 + BPF 过滤器 ──────────────────────
bool DAQConnection::openIface(const NetworkInterfaceInfo &ifaceInfo, const quint32 hostIPv4, const quint16 hostPort,
                              const quint32 deviceIPv4, const quint16 devicePort) {
    static char errbuf[PCAP_ERRBUF_SIZE];
    if (pcapHandle_ && ifaceInfo != cachedIfaceInfo_) closeIface();
    if (!pcapHandle_) {
        pcapHandle_ = pcap_open_live(ifaceInfo.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
        if (!pcapHandle_) {
            appStatus_.showMessage("网络设备未连接");
            return false;
        }
        cachedIfaceInfo_ = ifaceInfo;
    }
    if (!setFilter(hostIPv4, hostPort, deviceIPv4, devicePort)) {
        closeIface();
        return false;
    }
    return true;
}

bool DAQConnection::setFilter(const quint32 hostIPv4, const quint16 hostPort, const quint32 deviceIPv4,
                              const quint16 devicePort) {
    if (filterSet_) {
        if (hostIPv4 != cachedHostIPv4_ || hostPort != cachedHostPort_ || deviceIPv4 != cachedDeviceIPv4_
            || devicePort != cachedDevicePort_)
            resetFilter();
    }
    if (!filterSet_) {
        const QString filterStr = QStringLiteral(
            "(arp dst host %1 and arp[6:2] = 1) or "
            "(dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
            .arg(IPv4ParamForLineEdit::format(hostIPv4), IntParamForLineEdit::format(hostPort),
                 IPv4ParamForLineEdit::format(deviceIPv4), IntParamForLineEdit::format(devicePort));
        bpf_program fcode{};
        if (pcap_compile(pcapHandle_, &fcode, filterStr.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0) {
            appStatus_.showMessage("无法生成 BPF 过滤器");
            return false;
        }
        if (pcap_setfilter(pcapHandle_, &fcode) < 0) {
            appStatus_.showMessage("无法安装 BPF 过滤器");
            pcap_freecode(&fcode);
            return false;
        }
        pcap_freecode(&fcode);
        filterSet_ = true;
        cachedHostIPv4_ = hostIPv4;
        cachedHostPort_ = hostPort;
        cachedDeviceIPv4_ = deviceIPv4;
        cachedDevicePort_ = devicePort;
    }
    start();
    return true;
}

void DAQConnection::closeIface() {
    resetFilter();
    if (!pcapHandle_) return;
    pcap_close(pcapHandle_);
    pcapHandle_ = nullptr;
}

void DAQConnection::resetFilter() {
    stop();
    filterSet_ = false;
}

// ── pcapCallback → 分发 UDP / ARP ──────────────────────────
void DAQConnection::pcapCallback(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet) {
    if (pkthdr->caplen != pkthdr->len) return;
    auto *self = reinterpret_cast<DAQConnection *>(user);
    switch (qFromBigEndian<quint16>(packet + 12)) {
        case 0x0800: // IPv4/UDP
            self->udpPacketReceived(std::make_shared<const QByteArray>(
                reinterpret_cast<const char *>(packet + 42), static_cast<int>(pkthdr->caplen) - 42));
            break;
        case 0x0806: // ARP
            // ReSharper disable once CppNoDiscardExpression
            DAQStaticToolkit::sendARPReply(self->pcapHandle_, self->cachedIfaceInfo_.macAddress, self->cachedHostIPv4_,
                                           QByteArray(reinterpret_cast<const char *>(packet + 22), 6),
                                           qFromBigEndian<quint32>(packet + 28));
            break;
        default: break;
    }
}
