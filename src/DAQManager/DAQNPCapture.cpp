#include "DAQNPCapture.h"
#include <QDateTime>
#include <QtEndian>

// ============================================================
// 构造 / 析构
// ============================================================
DAQNPCapture::DAQNPCapture(AppParamStore &params, QObject *parent)
    : QThread(parent)
      , params_(params) {
    receiveTimer_.setSingleShot(true);

    // 超时 → 重启（Loop 模式）
    connect(&receiveTimer_, &QTimer::timeout,
            this, &DAQNPCapture::restartReceive);

    // 信号自连（跨线程，Qt 自动排队到主线程）
    connect(this, &DAQNPCapture::receiveNeedRestart,
            this, &DAQNPCapture::restartReceive);
    connect(this, &DAQNPCapture::receiveFinished,
            this, &DAQNPCapture::stopReceive);
    connect(this, &DAQNPCapture::runAutoExit,
            this, &DAQNPCapture::disconnectFromDevice);
}

DAQNPCapture::~DAQNPCapture() { disconnectFromDevice(); }

// ============================================================
// PTZ 角度缓存
// ============================================================
void DAQNPCapture::updateAngles(double longitude, double latitude) {
    longitude_ = longitude;
    latitude_ = latitude;
}

// ============================================================
// 连接管理
// ============================================================
bool DAQNPCapture::isConnected() const { return QThread::isRunning(); }

bool DAQNPCapture::connectToDevice() {
    if (!openIface())
        return false;

    // 连接成功：更新状态栏网络配置显示
    const auto &iface = params_.networkInterface.value();
    params_.statusBar.setDAQNetworkStatus(
        iface.friendlyName,
        QHostAddress(params_.hostIPv4.value()).toString(),
        QString::number(params_.hostPort.value()),
        QHostAddress(params_.deviceIPv4.value()).toString(),
        QString::number(params_.devicePort.value()));
    return true;
}

void DAQNPCapture::disconnectFromDevice() {
    closeIface();
    params_.statusBar.resetDAQNetworkStatus();
}

// ============================================================
// 内部：打开 / 关闭网卡 + 安装 / 卸载 BPF 过滤器
// ============================================================
bool DAQNPCapture::openIface() {
    static char errbuf[PCAP_ERRBUF_SIZE];

    const QString currentPcapName = params_.networkInterface.value().pcapDeviceName;

    // 如果网卡已切换，先关闭旧句柄
    if (pcapHandle_ && currentPcapName != cachedIfacePcapName_)
        closeIface();

    if (!pcapHandle_) {
        pcapHandle_ = pcap_open_live(currentPcapName.toLocal8Bit().constData(),
                                     65536, // snapshot length
                                     1, // promiscuous mode
                                     100, // read timeout (ms)
                                     errbuf);
        if (!pcapHandle_) {
            params_.statusBar.showMessage(tr("无法连接网络设备"));
            return false;
        }
        cachedIfacePcapName_ = currentPcapName;
    }

    if (!setFilter()) {
        closeIface();
        return false;
    }
    return true;
}

bool DAQNPCapture::setFilter() {
    const QHostAddress currentIP(params_.hostIPv4.value());
    const int currentPort = params_.hostPort.value();

    // 如果 IP/端口已变化，卸载旧过滤器
    if (filterSet_) {
        if (!currentIP.isEqual(cachedHostIP_) || currentPort != cachedHostPort_)
            resetFilter();
    }

    if (!filterSet_) {
        const QString filterStr =
                QStringLiteral("(arp dst host %1 and arp[6:2] = 1)"
                    " or (dst host %1 and udp dst port %2)")
                .arg(currentIP.toString())
                .arg(currentPort);

        struct bpf_program fcode;
        if (pcap_compile(pcapHandle_,
                         &fcode,
                         filterStr.toLocal8Bit().constData(),
                         1, PCAP_NETMASK_UNKNOWN) < 0) {
            params_.statusBar.showMessage(tr("无法生成 BPF 过滤器"));
            return false;
        }
        if (pcap_setfilter(pcapHandle_, &fcode) < 0) {
            params_.statusBar.showMessage(tr("无法安装 BPF 过滤器"));
            pcap_freecode(&fcode);
            return false;
        }
        pcap_freecode(&fcode);
        filterSet_ = true;
        cachedHostIP_ = currentIP;
        cachedHostPort_ = currentPort;
    }

    QThread::start();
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

// ============================================================
// QThread::run — 阻塞于 pcap_loop
// ============================================================
void DAQNPCapture::run() {
    // pcap_loop 返回 -2 代表 pcap_breakloop 主动中止，其他值表示错误
    if (pcap_loop(pcapHandle_, -1,
                  DAQNPCapture::pcapCallback,
                  reinterpret_cast<u_char *>(this)) != -2) {
        params_.statusBar.showMessage(tr("网络设备异常断开"));
        emit runAutoExit();
    }
}

void DAQNPCapture::stop() {
    if (QThread::isRunning()) {
        pcap_breakloop(pcapHandle_);
        QThread::wait();
    }
}

// ============================================================
// pcapCallback → 分发 UDP / ARP
// ============================================================
void DAQNPCapture::pcapCallback(u_char *user,
                                const struct pcap_pkthdr *pkthdr,
                                const u_char *packet) {
    if (pkthdr->caplen != pkthdr->len)
        return;

    auto *self = reinterpret_cast<DAQNPCapture *>(user);
    const quint16 etherType = qFromBigEndian<quint16>(packet + 12);

    switch (etherType) {
        case 0x0800: // IPv4/UDP（结合过滤器确认）
            self->udpReceiver(packet + 42, static_cast<int>(pkthdr->caplen) - 42);
            break;
        case 0x0806: // ARP
            self->sendARPReply(QByteArray(reinterpret_cast<const char *>(packet + 22), 6),
                               QHostAddress(qFromBigEndian<quint32>(packet + 28)));
            break;
        default:
            break;
    }
}

// ============================================================
// udpReceiver — 在接收线程内被 pcapCallback 调用
// ============================================================
void DAQNPCapture::udpReceiver(const u_char *packet, int length) {
    using namespace AppConfig::UDPPacketConfig;

    if (receiveFlag_.load(std::memory_order_relaxed) == ReceiveFlag::None)
        return;
    if (length != udpPacketSize)
        return;

    const std::size_t offset = packetOfBuffer_ * static_cast<std::size_t>(udpPacketSize);
    std::memcpy(fftBuffer_ + offset, packet, static_cast<std::size_t>(udpPacketSize));
    ++packetOfBuffer_;

    if (packetOfBuffer_ < allSpecPacket)
        return;

    // 一帧完整 FFT 数据到齐
    params_.statusBar.setDAQReceiveStatus(static_cast<int>(fftID_), true);
    packetOfBuffer_ = 0;

    const double lon = longitude_;
    const double lat = latitude_;

    QString timeStem, fileStem;
    if (!sessionDir_.isEmpty()) {
        timeStem = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        fileStem = QStringLiteral("%1_%2_%3")
                .arg(timeStem)
                .arg(lon, 0, 'f', 2)
                .arg(lat, 0, 'f', 2);
    }

    auto frame = std::make_shared<const QByteArray>(
        reinterpret_cast<const char *>(fftBuffer_),
        static_cast<int>(allSpecByte));

    emit oneFFTReceived(frame, sessionDir_, fileStem, timeStem, lon, lat);
    ++fftID_;

    if (receiveFlag_.load(std::memory_order_relaxed) == ReceiveFlag::OneShot)
        emit receiveFinished(); // 跨线程：Qt 排队到主线程
    else
        emit receiveNeedRestart(); // 跨线程：Qt 排队到主线程
}

// ============================================================
// 参数下发
// ============================================================
bool DAQNPCapture::sendParamsGain(int gain) {
    if (!pcapHandle_) {
        params_.statusBar.showMessage(tr("网络设备未连接，无法发送参数"));
        return false;
    }
    const QByteArray pkt = buildParamsPacket(0x02, static_cast<quint16>(gain));
    if (pcap_sendpacket(pcapHandle_,
                        reinterpret_cast<const u_char *>(pkt.constData()),
                        pkt.size())) {
        params_.statusBar.showMessage(tr("采集参数：增益 发送失败"));
        return false;
    }
    return true;
}

bool DAQNPCapture::sendParamsMaxValue(int maxValue) {
    if (!pcapHandle_) {
        params_.statusBar.showMessage(tr("网络设备未连接，无法发送参数"));
        return false;
    }
    const QByteArray pkt = buildParamsPacket(0x03, static_cast<quint16>(maxValue));
    if (pcap_sendpacket(pcapHandle_,
                        reinterpret_cast<const u_char *>(pkt.constData()),
                        pkt.size())) {
        params_.statusBar.showMessage(tr("采集参数：最大值 发送失败"));
        return false;
    }
    return true;
}

bool DAQNPCapture::sendParamsDuration(int durationSec) {
    if (!pcapHandle_) {
        params_.statusBar.showMessage(tr("网络设备未连接，无法发送参数"));
        return false;
    }
    const QByteArray pkt = buildParamsPacket(0x04, static_cast<quint16>(durationSec));
    if (pcap_sendpacket(pcapHandle_,
                        reinterpret_cast<const u_char *>(pkt.constData()),
                        pkt.size())) {
        params_.statusBar.showMessage(tr("采集参数：累积时间 发送失败"));
        return false;
    }
    return true;
}

bool DAQNPCapture::sendARPReply(const QByteArray &dstMAC, const QHostAddress &dstIP) {
    const QByteArray pkt = DAQStaticToolkit::BuildARPPacket(
        params_.networkInterface.value().macAddress,
        QHostAddress(params_.hostIPv4.value()),
        dstMAC, dstIP);
    if (pcap_sendpacket(pcapHandle_,
                        reinterpret_cast<const u_char *>(pkt.constData()),
                        pkt.size())) {
        params_.statusBar.showMessage(tr("ARP 应答帧发送失败"));
        return false;
    }
    return true;
}

QByteArray DAQNPCapture::buildParamsPacket(quint8 paramsType, quint16 paramsValue) {
    QByteArray payload;
    payload.append(static_cast<char>(0xAA));
    payload.append(static_cast<char>(paramsType));
    payload.append(static_cast<char>((paramsValue >> 8) & 0xFF));
    payload.append(static_cast<char>(paramsValue & 0xFF));

    return DAQStaticToolkit::BuildUDPPacket(
        params_.networkInterface.value().macAddress,
        params_.deviceMAC.value(),
        QHostAddress(params_.hostIPv4.value()),
        QHostAddress(params_.deviceIPv4.value()),
        static_cast<quint16>(params_.hostPort.value()),
        static_cast<quint16>(params_.devicePort.value()),
        payload);
}

// ============================================================
// 接收控制
// ============================================================
void DAQNPCapture::sendStartReceive() {
    // 硬件握手包（内容与 V6 保持一致）
    static const quint8 params0[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    static const quint8 params1[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };

    if (!pcapHandle_) {
        params_.statusBar.showMessage(tr("网络设备未连接，无法发送启动指令"));
        return;
    }

    auto send = [this](const quint8 *raw, int sz) {
        const QByteArray pkt = DAQStaticToolkit::BuildUDPPacket(
            params_.networkInterface.value().macAddress,
            params_.deviceMAC.value(),
            QHostAddress(params_.hostIPv4.value()),
            QHostAddress(params_.deviceIPv4.value()),
            static_cast<quint16>(params_.hostPort.value()),
            static_cast<quint16>(params_.devicePort.value()),
            QByteArray(reinterpret_cast<const char *>(raw), sz));
        pcap_sendpacket(pcapHandle_,
                        reinterpret_cast<const u_char *>(pkt.constData()),
                        pkt.size());
    };

    send(params0, static_cast<int>(sizeof(params0)));
    send(params1, static_cast<int>(sizeof(params1)));
}

bool DAQNPCapture::startReceive(bool isLoop, int durationSec, const QString &sessionDir) {
    if (receiveFlag_.load(std::memory_order_relaxed) != ReceiveFlag::None) {
        params_.statusBar.showMessage(tr("采集模块运行中，不能重复启动"));
        return false;
    }

    sessionDir_ = sessionDir;
    packetOfBuffer_ = 0;
    receiveTimer_.setInterval((durationSec + 2) * 1000);

    receiveFlag_.store(isLoop ? ReceiveFlag::Always : ReceiveFlag::OneShot,
                       std::memory_order_relaxed);

    sendStartReceive();
    receiveTimer_.start();
    return true;
}

bool DAQNPCapture::restartReceive() {
    if (receiveFlag_.load(std::memory_order_relaxed) == ReceiveFlag::None) {
        params_.statusBar.showMessage(tr("采集模块未运行，不能重启"));
        return false;
    }
    packetOfBuffer_ = 0;
    sendStartReceive();
    receiveTimer_.start();
    return true;
}

void DAQNPCapture::stopReceive() {
    receiveTimer_.stop();
    packetOfBuffer_ = 0;
    receiveFlag_.store(ReceiveFlag::None, std::memory_order_relaxed);
}
