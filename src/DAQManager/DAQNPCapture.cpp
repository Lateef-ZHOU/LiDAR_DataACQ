#include "DAQNPCapture.h"
#include <QDateTime>
#include <QtEndian>

// ============================================================
// 构造 / 析构
// ============================================================
DAQNPCapture::DAQNPCapture(const AppStatusBar &appStatus, QObject *parent) : QThread(parent),
                                                                             appStatus_(appStatus) {
    receiveTimer_.setSingleShot(true);

    // 超时 → 重启（Loop 模式）
    connect(&receiveTimer_, &QTimer::timeout, this, &DAQNPCapture::restartReceive);

    // 信号自连（跨线程，Qt 自动排队到主线程）
    connect(this, &DAQNPCapture::oneSPECReceived, this, &DAQNPCapture::specReceivedSlot);
    connect(this, &DAQNPCapture::connectionLost, this, &DAQNPCapture::disconnectFromDevice);
}

DAQNPCapture::~DAQNPCapture() { disconnectFromDevice(); }

bool DAQNPCapture::connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4,
                                   const quint16 &hostPort, const quint32 &deviceIPv4, const quint16 &devicePort) {
    if (!openIface(ifaceInfo, hostIPv4, hostPort, deviceIPv4, devicePort)) { return false; }

    // 连接成功：更新状态栏网络配置显示
    appStatus_.setDAQNetworkStatus(ifaceInfo.friendlyName, IPv4ParamForLineEdit::format(hostIPv4),
                                   IntParamForLineEdit::format(hostPort), IPv4ParamForLineEdit::format(deviceIPv4),
                                   IntParamForLineEdit::format(devicePort));
    return true;
}

void DAQNPCapture::disconnectFromDevice() {
    closeIface();
    appStatus_.resetDAQNetworkStatus();
}

// ============================================================
// QThread::run — 阻塞于 pcap_loop
// ============================================================
void DAQNPCapture::run() {
    // pcap_loop 返回 -2 代表 pcap_breakloop 主动中止，其他值表示错误
    if (pcap_loop(pcapHandle_, -1, pcapCallback, reinterpret_cast<u_char *>(this)) == -2) { return; }
    appStatus_.showMessage("网络设备异常断开");
    //先让上级清空状态，然后载清空自己的状态
    if (receiveFlag_.load(std::memory_order_acquire) != ReceiveFlag::None) {
        emit receiveError(); //发给上级，让上级清空自己的连接状态
        stopReceive();
    }
    emit connectionLost(); //自己消费，用于异常断开时清空自己的连接状态
}

void DAQNPCapture::stop() {
    if (!isRunning()) { return; }
    pcap_breakloop(pcapHandle_);
    wait();
}


// ============================================================
// 内部：打开 / 关闭网卡 + 安装 / 卸载 BPF 过滤器
// ============================================================
bool DAQNPCapture::openIface(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4, const quint16 &hostPort,
                             const quint32 &deviceIPv4, const quint16 &devicePort) {
    static char errbuf[PCAP_ERRBUF_SIZE];

    // 如果网卡已切换，先关闭旧句柄
    if (pcapHandle_ && ifaceInfo != cachedIfaceInfo_) { closeIface(); }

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

bool DAQNPCapture::setFilter(const quint32 &hostIPv4, const quint16 &hostPort, const quint32 &deviceIPv4,
                             const quint16 &devicePort) {
    // 如果 IP/端口已变化，卸载旧过滤器
    if (filterSet_) {
        if (hostIPv4 != cachedHostIPv4_ || hostPort != cachedHostPort_ || deviceIPv4 != cachedDeviceIPv4_ || devicePort
            != cachedDevicePort_) { resetFilter(); }
    }

    if (!filterSet_) {
        const QString filterStr = QStringLiteral(
            "(arp dst host %1 and arp[6:2] = 1) or " "(dst host %1 and udp dst port %2 and src host %3 "
            "and udp src port %4)").arg(IPv4ParamForLineEdit::format(hostIPv4), IntParamForLineEdit::format(hostPort),
                                        IPv4ParamForLineEdit::format(deviceIPv4),
                                        IntParamForLineEdit::format(devicePort));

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

void DAQNPCapture::closeIface() {
    resetFilter();
    if (pcapHandle_) {
        pcap_close(pcapHandle_);
        pcapHandle_ = nullptr;
    }
}

void DAQNPCapture::resetFilter() {
    stop();
    filterSet_ = false;
}
void DAQNPCapture::clearConnectiom() {
    if (!isRunning()) {
        return;
    }
    emit connectionLost();
    disconnectFromDevice();

}

// ============================================================
// 参数下发
// ============================================================
bool DAQNPCapture::sendParamsGain(const quint16 &gain) const {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接，无法发送参数");
        return false;
    }
    QByteArray payload;
    payload.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    payload.append(static_cast<char>(0x02));
    payload.append(static_cast<char>(gain >> 8 & 0xFF));
    payload.append(static_cast<char>(gain & 0xFF));

    if (!DAQStaticToolkit::sendUDPPacket(pcapHandle_, cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
                                         cachedHostIPv4_, cachedDeviceIPv4_, cachedHostPort_, cachedDevicePort_,
                                         payload)) {
        appStatus_.showMessage("采集参数：增益 发送失败");
        return false;
    }
    return true;
}

bool DAQNPCapture::sendParamsMaxValue(const quint16 &maxValue) const {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接，无法发送参数");
        return false;
    }
    QByteArray payload;
    payload.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    payload.append(static_cast<char>(0x03));
    payload.append(static_cast<char>(maxValue >> 8 & 0xFF));
    payload.append(static_cast<char>(maxValue & 0xFF));

    if (!DAQStaticToolkit::sendUDPPacket(pcapHandle_, cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
                                         cachedHostIPv4_, cachedDeviceIPv4_, cachedHostPort_, cachedDevicePort_,
                                         payload)) {
        appStatus_.showMessage("采集参数：最大值 发送失败");
        return false;
    }
    return true;
}

bool DAQNPCapture::sendParamsDuration(const quint16 &durationSec) const {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接，无法发送参数");
        return false;
    }
    QByteArray payload;
    payload.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    payload.append(static_cast<char>(0x04));
    payload.append(static_cast<char>(durationSec >> 8 & 0xFF));
    payload.append(static_cast<char>(durationSec & 0xFF));

    if (!DAQStaticToolkit::sendUDPPacket(pcapHandle_, cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
                                         cachedHostIPv4_, cachedDeviceIPv4_, cachedHostPort_, cachedDevicePort_,
                                         payload)) {
        appStatus_.showMessage("采集参数：累积时间 发送失败");
        return false;
    }
    return true;
}

bool DAQNPCapture::startReceiveTRY() const {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接，不能开启采集");
        return false;
    }
    if (receiveFlag_.load(std::memory_order_acquire) != ReceiveFlag::None) {
        appStatus_.showMessage("采集模块运行中，不能重复启动");
        return false;
    }
    return true;
}

bool DAQNPCapture::startReceive(const bool &isLoop, const bool &saveDataFlag, const int &durationSec,
                                const QString &sessionName, const QDateTime &sessionTime, const double &longitude,
                                const double &latitude) {
    if (!startReceiveTRY()) { return false; }
    cachedSaveDataFlag_ = saveDataFlag;
    cachedDurationSec_ = durationSec;
    cachedSessionName_ = sessionName;
    cachedSessionTime_ = sessionTime;
    cachedLongitude_ = longitude;
    cachedLatitude_ = latitude;
    packetOfBuffer_ = 0;
    receiveFlag_.store(isLoop ? ReceiveFlag::Always : ReceiveFlag::OneShot, std::memory_order_release);
    if (!sendRecvRequest(durationSec)) { return false; }
    receiveTimer_.setInterval((durationSec + 2) * 1000);
    receiveTimer_.start();
    return true;
}

void DAQNPCapture::stopReceive() {
    receiveTimer_.stop();
    receiveFlag_.store(ReceiveFlag::None, std::memory_order_release);
}

bool DAQNPCapture::restartReceiveTRY() const {
    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接，不能重新启动");
        return false;
    }
    if (receiveFlag_.load(std::memory_order_acquire) == ReceiveFlag::None) {
        appStatus_.showMessage("采集模块未运行，不能重新启动");
        return false;
    }
    return true;
}

bool DAQNPCapture::restartReceive() {
    if (!restartReceiveTRY()) { return false; }
    packetOfBuffer_ = 0;
    if (!sendRecvRequest(cachedDurationSec_)) { return false; }

    receiveTimer_.start();
    return true;
}

void DAQNPCapture::specReceivedSlot() {
    switch (receiveFlag_.load(std::memory_order_acquire)) {
        case ReceiveFlag::None: break;
        case ReceiveFlag::OneShot: stopReceive();
            break;
        case ReceiveFlag::Always: {
            if (!restartReceive()) {
                stopReceive();
                appStatus_.showMessage("数据采集异常停止");
                emit receiveError(); //发给上级，让上级清空自己的连接状态
            }
            break;
        }
    }
}

bool DAQNPCapture::sendRecvRequest(const quint16 &) const {
    // 硬件握手包（内容与 V6 保持一致）
    static const quint8 params0[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    static const quint8 params1[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };

    if (!isRunning()) {
        appStatus_.showMessage("网络设备未连接，无法发送启动指令");
        return false;
    }
    if (!DAQStaticToolkit::sendUDPPacket(pcapHandle_, cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
                                         cachedHostIPv4_, cachedDeviceIPv4_, cachedHostPort_, cachedDevicePort_,
                                         QByteArray(reinterpret_cast<const char *>(params0), sizeof(params0))) || !
        DAQStaticToolkit::sendUDPPacket(pcapHandle_, cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
                                        cachedHostIPv4_, cachedDeviceIPv4_, cachedHostPort_, cachedDevicePort_,
                                        QByteArray(reinterpret_cast<const char *>(params1), sizeof(params1)))) {
        appStatus_.showMessage("采集指令发送失败");
        return false;
    }
    return true;
}

// pcapCallback → 分发 UDP / ARP
// ============================================================
void DAQNPCapture::pcapCallback(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet) {
    if (pkthdr->caplen != pkthdr->len) return;

    auto *self = reinterpret_cast<DAQNPCapture *>(user);
    // etherType
    switch (qFromBigEndian<quint16>(packet + 12)) {
        case 0x0800: // IPv4/UDP（结合过滤器确认）
            self->udpReceiver(packet + 42, static_cast<int>(pkthdr->caplen) - 42);
            break;
        case 0x0806: { // ARP
            [[maybe_unused]] const bool replyOk = DAQStaticToolkit::sendARPReply(
                self->pcapHandle_, self->cachedIfaceInfo_.macAddress, self->cachedHostIPv4_,
                QByteArray(reinterpret_cast<const char *>(packet + 22), 6), qFromBigEndian<quint32>(packet + 28));
            break;
        }
        default: break;
    }
}

// ============================================================
// udpReceiver — 在接收线程内被 pcapCallback 调用
// ============================================================
void DAQNPCapture::udpReceiver(const u_char *packet, const int length) {
    using namespace AppConfig::UDPPacketConfig;

    if (receiveFlag_.load(std::memory_order_acquire) == ReceiveFlag::None) { return; }
    if (length != udpPacketByte) {
        appStatus_.showMessage("数据包长度不符，丢弃");
        return;
    }

    const std::size_t offset = packetOfBuffer_ * udpPacketByte;
    std::memcpy(specBuffer_ + offset, packet, length);
    ++packetOfBuffer_;

    if (packetOfBuffer_ < allSpecPacket) { return; }
    const QDateTime specTime = QDateTime::currentDateTime();
    // 一帧完整 SPEC 数据到齐
    appStatus_.setDAQReceiveStatus(static_cast<int>(specID_), true);
    packetOfBuffer_ = 0;

    const auto frame = std::make_shared<const QByteArray>(reinterpret_cast<const char *>(specBuffer_),
                                                          static_cast<int>(allSpecByte));

    emit oneSPECReceived(frame, cachedSaveDataFlag_, cachedSessionName_, cachedSessionTime_, specTime, cachedLongitude_,
                         cachedLatitude_);
    ++specID_;
}
