#include "DAQDevice.h"
#include <QtEndian>
#include "DAQStaticToolkit.h"
#include "Params/ParamForLineEdit.h"

DAQDevice::DAQDevice(const AppStatusBar &appStatus, QObject *parent) : QThread(parent),
                                                                       appStatus_(appStatus) {
    receiveTimer_.setSingleShot(true);
    connect(&receiveTimer_, &QTimer::timeout, this, &DAQDevice::restartReceive);
    connect(this, &DAQDevice::oneSPECReceived, this, &DAQDevice::onSpecReceived);
    connect(this, &DAQDevice::connectionError, this, &DAQDevice::disconnectFromDevice);
}

DAQDevice::~DAQDevice() { disconnectFromDevice(); }

// ── 连接 ────────────────────────────────────────────────────
bool DAQDevice::connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 hostIPv4, const quint16 hostPort,
                                const quint32 deviceIPv4, const quint16 devicePort) {
    if (!openIface(ifaceInfo, hostIPv4, hostPort, deviceIPv4, devicePort)) return false;
    appStatus_.setDAQNetworkStatus(ifaceInfo.friendlyName, IPv4ParamForLineEdit::format(hostIPv4),
                                   IntParamForLineEdit::format(hostPort), IPv4ParamForLineEdit::format(deviceIPv4),
                                   IntParamForLineEdit::format(devicePort));
    appStatus_.showMessage("网络设备连接成功");
    return true;
}

void DAQDevice::disconnectFromDevice() {
    closeIface();
    appStatus_.resetDAQNetworkStatus();
    appStatus_.showMessage("网络设备已断开");
}

bool DAQDevice::rawSend(const QByteArray &payload) const {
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
void DAQDevice::run() {
    if (pcap_loop(pcapHandle_, -1, pcapCallback, reinterpret_cast<u_char *>(this)) != -2) {
        emit connectionError();
        appStatus_.showMessage("网络设备异常断开");
    }
    doRelease();
}

void DAQDevice::stop() {
    if (!isRunning()) return;
    pcap_breakloop(pcapHandle_);
    wait();
}

// ── 内部：pcap I/O ──────────────────────────────────────────
bool DAQDevice::openIface(const NetworkInterfaceInfo &ifaceInfo, const quint32 hostIPv4, const quint16 hostPort,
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

bool DAQDevice::setFilter(const quint32 hostIPv4, const quint16 hostPort, const quint32 deviceIPv4,
                          const quint16 devicePort) {
    if (filterSet_ && (hostIPv4 != cachedHostIPv4_ || hostPort != cachedHostPort_ || deviceIPv4 != cachedDeviceIPv4_ ||
                       devicePort != cachedDevicePort_)) resetFilter();
    if (!filterSet_) {
        const QString filterStr = QStringLiteral(
                    "(arp dst host %1 and arp[6:2] = 1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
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

void DAQDevice::closeIface() {
    resetFilter();
    if (pcapHandle_) {
        pcap_close(pcapHandle_);
        pcapHandle_ = nullptr;
    }
}

void DAQDevice::resetFilter() {
    stop();
    filterSet_ = false;
}

void DAQDevice::pcapCallback(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet) {
    if (pkthdr->caplen != pkthdr->len) return;
    auto *self = reinterpret_cast<DAQDevice *>(user);
    switch (qFromBigEndian<quint16>(packet + 12)) {
        case 0x0800: self->onUdpPacket(
                std::make_shared<const QByteArray>(reinterpret_cast<const char *>(packet + 42),
                                                   static_cast<int>(pkthdr->caplen) - 42));
            break;
        case 0x0806: DAQStaticToolkit::sendARPReply(self->pcapHandle_, self->cachedIfaceInfo_.macAddress,
                                                    self->cachedHostIPv4_,
                                                    QByteArray(reinterpret_cast<const char *>(packet + 22), 6),
                                                    qFromBigEndian<quint32>(packet + 28));
            break;
        default: break;
    }
}

// ── 令牌鉴权 ────────────────────────────────────────────────
bool DAQDevice::tryLock(std::shared_ptr<const PlanToken> token) {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接");
        return false;
    }
    if (cachedToken_ && cachedToken_ != token) {
        appStatus_.showMessage("DAQ 设备被占用");
        return false;
    }
    cachedToken_ = std::move(token);
    tokenConnection_ = connect(cachedToken_.get(), &QObject::destroyed, this, [this] { doRelease(); });
    return true;
}

void DAQDevice::release(const std::shared_ptr<const PlanToken> &token) {
    if (!cachedToken_ || cachedToken_ != token) return;
    doRelease();
}

void DAQDevice::doRelease() {
    if (!cachedToken_) { return; }
    disconnect(tokenConnection_);
    cachedToken_.reset();
    doStopReceive();
}

// ── SPEC 接收 ────────────────────────────────────────────────
bool DAQDevice::startReceive(DAQRunPlan plan) {
    if (!isRunning()) { return false; }
    if (!tryLock(std::shared_ptr(plan.token))) { return false; }
    if (plan.mode == DAQRunPlan::Mode::Stop) {
        doStopReceive();
        emit receiveFinished(std::move(plan));
        return true;
    }
    cachedPlan_.emplace(std::move(plan));
    packetOfBuffer_ = 0;
    receiveTimer_.setInterval((cachedPlan_->durationSec + 2) * 1000);
    sendRecvRequest();
    receiveTimer_.start();
    return true;
}

void DAQDevice::stopReceive(std::shared_ptr<const PlanToken> token) {
    if (!cachedToken_ || cachedToken_ != token) return;
    doStopReceive();
}

void DAQDevice::doStopReceive() {
    receiveTimer_.stop();
    cachedPlan_.reset();
}

bool DAQDevice::restartReceive() {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接");
        return false;
    }
    if (!cachedPlan_) {
        appStatus_.showMessage("采集模块未运行");
        return false;
    }
    packetOfBuffer_ = 0;
    sendRecvRequest();
    receiveTimer_.start();
    return true;
}

bool DAQDevice::sendRecvRequest() const {
    static const quint8 p0[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    static const quint8 p1[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    static const auto p0QObj = QByteArray(reinterpret_cast<const char *>(p0), sizeof(p0));
    static const auto p1QObj = QByteArray(reinterpret_cast<const char *>(p1), sizeof(p1));

    return rawSend(p0QObj) && rawSend(p1QObj);
}

void DAQDevice::onSpecReceived(DAQResult) {
    if (!cachedPlan_) return;
    if (cachedPlan_->mode == DAQRunPlan::Mode::Loop) restartReceive();
    else {
        emit receiveFinished(std::move(*cachedPlan_));
        doStopReceive();
    }
}

void DAQDevice::onUdpPacket(const std::shared_ptr<const QByteArray> &data) {
    using namespace AppConfig::UDPPacketConfig;
    if (!cachedPlan_) return;
    if (data->size() != udpPacketByte) {
        appStatus_.setDAQReceiveStatus(static_cast<int>(specID_), false);
        return;
    }
    const std::size_t offset = packetOfBuffer_ * udpPacketByte;
    std::memcpy(specBuffer_ + offset, data->constData(), data->size());
    ++packetOfBuffer_;
    if (packetOfBuffer_ < allSpecPacket) return;
    packetOfBuffer_ = 0;
    appStatus_.setDAQReceiveStatus(static_cast<int>(specID_++), true);
    cachedPlan_->rawFrame = std::make_shared<const QByteArray>(
        reinterpret_cast<const char *>(specBuffer_), static_cast<int>(allSpecByte));
    emit oneSPECReceived(cachedPlan_->makeResult());
}
