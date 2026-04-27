#include "DAQNPCapture.h"
#include <QDateTime>
#include <QtEndian>

// ============================================================
// 构造 / 析构
// ============================================================
DAQNPCapture::DAQNPCapture(const AppStatusBar &appStatus, QObject *parent)
    : QThread(parent), appStatus_(appStatus)
{
  receiveTimer_.setSingleShot(true);

  // 超时 → 重启（Loop 模式）
  connect(&receiveTimer_, &QTimer::timeout, this,
          &DAQNPCapture::restartReceive);

  // 信号自连（跨线程，Qt 自动排队到主线程）
  connect(this, &DAQNPCapture::receiveNeedRestart, this,
          &DAQNPCapture::restartReceive);
  connect(this, &DAQNPCapture::receiveFinished, this,
          &DAQNPCapture::stopReceive);
  connect(this, &DAQNPCapture::runAutoExit, this,
          &DAQNPCapture::disconnectFromDevice);
}
DAQNPCapture::~DAQNPCapture() { disconnectFromDevice(); }

// ============================================================
// 连接管理
// ============================================================
bool DAQNPCapture::isConnected() const { return QThread::isRunning(); }

bool DAQNPCapture::connectToDevice(const NetworkInterfaceInfo &ifaceInfo,
                                   const quint32 &hostIPv4, const int &hostPort,
                                   const quint32 &deviceIPv4,
                                   const int &devicePort)
{
  if (!openIface(ifaceInfo, hostIPv4, hostPort, deviceIPv4, devicePort))
  {
    return false;
  }

  // 连接成功：更新状态栏网络配置显示
  appStatus_.setDAQNetworkStatus(ifaceInfo.friendlyName,
                                 IPv4ParamForLineEdit::format(hostIPv4),
                                 IntParamForLineEdit::format(hostPort),
                                 IPv4ParamForLineEdit::format(deviceIPv4),
                                 IntParamForLineEdit::format(devicePort));
  return true;
}

void DAQNPCapture::disconnectFromDevice()
{
  closeIface();
  appStatus_.resetDAQNetworkStatus();
}

// ============================================================
// 参数下发
// ============================================================
bool DAQNPCapture::sendParamsGain(int gain)
{
  if (!pcapHandle_)
  {
    appStatus_.showMessage(tr("网络设备未连接，无法发送参数"));
    return false;
  }
  if (const QByteArray pkt =
          buildParamsPacket(0x02, static_cast<quint16>(gain));
      pcap_sendpacket(pcapHandle_,
                      reinterpret_cast<const u_char *>(pkt.constData()),
                      pkt.size()))
  {
    appStatus_.showMessage(tr("采集参数：增益 发送失败"));
    return false;
  }
  return true;
}

bool DAQNPCapture::sendParamsMaxValue(const int maxValue) const
{
  if (!pcapHandle_)
  {
    appStatus_.showMessage(tr("网络设备未连接，无法发送参数"));
    return false;
  }
  const QByteArray pkt =
      buildParamsPacket(0x03, static_cast<quint16>(maxValue));
  if (pcap_sendpacket(pcapHandle_,
                      reinterpret_cast<const u_char *>(pkt.constData()),
                      pkt.size()))
  {
    appStatus_.showMessage(tr("采集参数：最大值 发送失败"));
    return false;
  }
  return true;
}

bool DAQNPCapture::sendParamsDuration(const int durationSec) const
{
  if (!pcapHandle_)
  {
    appStatus_.showMessage(tr("网络设备未连接，无法发送参数"));
    return false;
  }
  const QByteArray pkt =
      buildParamsPacket(0x04, static_cast<quint16>(durationSec));
  if (pcap_sendpacket(pcapHandle_,
                      reinterpret_cast<const u_char *>(pkt.constData()),
                      pkt.size()))
  {
    appStatus_.showMessage(tr("采集参数：累积时间 发送失败"));
    return false;
  }
  return true;
}

bool DAQNPCapture::sendARPReply(const QByteArray &dstMAC, const quint32 &dstIP)
{
  const QByteArray pkt = DAQStaticToolkit::BuildARPPacket(
      cachedIfaceInfo_.macAddress, cachedHostIPv4_, dstMAC, dstIP);
  if (pcap_sendpacket(pcapHandle_,
                      reinterpret_cast<const u_char *>(pkt.constData()),
                      pkt.size()))
  {
    appStatus_.showMessage(tr("ARP 应答帧发送失败"));
    return false;
  }
  return true;
}

bool DAQNPCapture::startReceive(const bool isLoop, const int durationSec,
                                const QString &sessionDir)
{
  if (receiveFlag_.load(std::memory_order_relaxed) != ReceiveFlag::None)
  {
    appStatus_.showMessage(tr("采集模块运行中，不能重复启动"));
    return false;
  }

  sessionDir_ = sessionDir;
  packetOfBuffer_ = 0;
  receiveTimer_.setInterval((durationSec + 2) * 1000);

  receiveFlag_.store(isLoop ? ReceiveFlag::Always : ReceiveFlag::OneShot,
                     std::memory_order_relaxed);

  sendStartReceive(TODO);
  receiveTimer_.start();
  return true;
}

void DAQNPCapture::stopReceive()
{
  receiveTimer_.stop();
  packetOfBuffer_ = 0;
  receiveFlag_.store(ReceiveFlag::None, std::memory_order_relaxed);
}

// ============================================================
// QThread::run — 阻塞于 pcap_loop
// ============================================================
void DAQNPCapture::run()
{
  // pcap_loop 返回 -2 代表 pcap_breakloop 主动中止，其他值表示错误
  if (pcap_loop(pcapHandle_, -1, DAQNPCapture::pcapCallback,
                reinterpret_cast<u_char *>(this)) != -2)
  {
    appStatus_.showMessage(tr("网络设备异常断开"));
    emit runAutoExit();
  }
}

void DAQNPCapture::stop()
{
  if (QThread::isRunning())
  {
    pcap_breakloop(pcapHandle_);
    QThread::wait();
  }
}

// ============================================================
// 内部：打开 / 关闭网卡 + 安装 / 卸载 BPF 过滤器
// ============================================================
bool DAQNPCapture::openIface(const NetworkInterfaceInfo &ifaceInfo,
                             const quint32 &hostIPv4, const int &hostPort,
                             const quint32 &deviceIPv4, const int &devicePort)
{
  static char errbuf[PCAP_ERRBUF_SIZE];

  // 如果网卡已切换，先关闭旧句柄
  if (pcapHandle_ && ifaceInfo != cachedIfaceInfo_)
  {
    closeIface();
  }

  if (!pcapHandle_)
  {
    pcapHandle_ =
        pcap_open_live(ifaceInfo.pcapDeviceName.toLocal8Bit().constData(),
                       65536, // snapshot length
                       1,     // promiscuous mode
                       100,   // read timeout (ms)
                       errbuf);
    if (!pcapHandle_)
    {
      appStatus_.showMessage(tr("无法连接网络设备"));
      return false;
    }
    cachedIfaceInfo_ = ifaceInfo;
  }

  if (!setFilter(hostIPv4, hostPort, deviceIPv4, devicePort))
  {
    closeIface();
    return false;
  }
  return true;
}

bool DAQNPCapture::setFilter(const quint32 hostIPv4, const int hostPort,
                             const quint32 &deviceIPv4, const int &devicePort)
{
  // 如果 IP/端口已变化，卸载旧过滤器
  if (filterSet_)
  {
    if (hostIPv4 != cachedHostIPv4_ || hostPort != cachedHostPort_ ||
        deviceIPv4 != cachedDeviceIPv4_ || devicePort != cachedDevicePort_)
    {
      resetFilter();
    }
  }

  if (!filterSet_)
  {
    const QString filterStr =
        QStringLiteral("(arp dst host %1 and arp[6:2] = 1) or "
                       "(dst host %1 and udp dst port %2 and src host %3 "
                       "and udp src port %4)")
            .arg(IPv4ParamForLineEdit::format(hostIPv4),
                 IntParamForLineEdit::format(hostPort),
                 IPv4ParamForLineEdit::format(deviceIPv4),
                 IntParamForLineEdit::format(devicePort));

    struct bpf_program fcode;
    if (pcap_compile(pcapHandle_, &fcode, filterStr.toLocal8Bit().constData(),
                     1, PCAP_NETMASK_UNKNOWN) < 0)
    {
      appStatus_.showMessage(tr("无法生成 BPF 过滤器"));
      return false;
    }
    if (pcap_setfilter(pcapHandle_, &fcode) < 0)
    {
      appStatus_.showMessage(tr("无法安装 BPF 过滤器"));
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

  QThread::start();
  return true;
}

void DAQNPCapture::closeIface()
{
  resetFilter();
  if (pcapHandle_)
  {
    pcap_close(pcapHandle_);
    pcapHandle_ = nullptr;
  }
}

void DAQNPCapture::resetFilter()
{
  stop();
  filterSet_ = false;
}

// ============================================================
// 接收控制
// ============================================================
void DAQNPCapture::sendStartReceive(const quint16) const
{
  // 硬件握手包（内容与 V6 保持一致）
  static const quint8 params0[] = {0,   16,  103, 0, 177, 134, 170, 0, 204, 221,
                                   238, 170, 32,  6, 0,   0,   0,   0, 0,   0,
                                   0,   0,   0,   0, 0,   0,   0,   0, 0};
  static const quint8 params1[] = {0,   16,  103, 0, 177, 134, 170, 0, 204, 221,
                                   238, 170, 54,  0, 0,   0,   0,   0, 0,   0,
                                   0,   0,   0,   0, 0,   0,   0,   0, 0};

  if (!pcapHandle_)
  {
    appStatus_.showMessage(tr("网络设备未连接，无法发送启动指令"));
    return;
  }
  const QByteArray pktParam0 = DAQStaticToolkit::BuildUDPPacket(
      cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
      IPv4ParamForLineEdit::format(cachedHostIPv4_),
      IPv4ParamForLineEdit::format(cachedDeviceIPv4_), cachedHostPort_,
      cachedDevicePort_,
      QByteArray(reinterpret_cast<const char *>(params0), sizeof(params0)));
  pcap_sendpacket(pcapHandle_,
                  reinterpret_cast<const u_char *>(pktParam0.constData()),
                  pktParam0.size());
  const QByteArray pktParam1 = DAQStaticToolkit::BuildUDPPacket(
      cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
      IPv4ParamForLineEdit::format(cachedHostIPv4_),
      IPv4ParamForLineEdit::format(cachedDeviceIPv4_), cachedHostPort_,
      cachedDevicePort_,
      QByteArray(reinterpret_cast<const char *>(params1), sizeof(params1)));
  pcap_sendpacket(pcapHandle_,
                  reinterpret_cast<const u_char *>(pktParam1.constData()),
                  pktParam1.size());
}

bool DAQNPCapture::restartReceive()
{
  if (receiveFlag_.load(std::memory_order_relaxed) == ReceiveFlag::None)
  {
    appStatus_.showMessage(tr("采集模块未运行，不能重启"));
    return false;
  }
  packetOfBuffer_ = 0;
  sendStartReceive(TODO);
  receiveTimer_.start();
  return true;
}

QByteArray DAQNPCapture::buildParamsPacket(const quint8 paramsType,
                                           const quint16 paramsValue) const
{
  QByteArray payload;
  payload.append(static_cast<char>(0xAA));
  payload.append(static_cast<char>(paramsType));
  payload.append(static_cast<char>((paramsValue >> 8) & 0xFF));
  payload.append(static_cast<char>(paramsValue & 0xFF));

  return DAQStaticToolkit::BuildUDPPacket(
      cachedIfaceInfo_.macAddress, cachedIfaceInfo_.macAddress,
      IPv4ParamForLineEdit::format(cachedHostIPv4_),
      IPv4ParamForLineEdit::format(cachedDeviceIPv4_), cachedHostPort_,
      cachedDevicePort_, payload);
}

/**
 * @brief Callback function for pcap to handle captured packets.
 *
 * This function is called by the pcap library every time a packet is
 * captured. It first checks if the captured length of the packet matches
 * the actual length. If not, it returns immediately. Otherwise, it casts
 * the user pointer back to the DAQNPCapture instance and processes the
 * packet based on its Ethernet type. For IPv4/UDP packets, it calls
 * udpReceiver with the relevant part of the packet. For ARP packets, it
 * sends an ARP reply.
 *
 * @param user Pointer to the user data (DAQNPCapture instance).
 * @param pkthdr Packet header that contains metadata about the packet.
 * @param packet The actual packet data.
 */
// pcapCallback → 分发 UDP / ARP
// ============================================================
void DAQNPCapture::pcapCallback(u_char *user, const struct pcap_pkthdr *pkthdr,
                                const u_char *packet)
{
  if (pkthdr->caplen != pkthdr->len)
    return;

  auto *self = reinterpret_cast<DAQNPCapture *>(user);
  // etherType
  switch (qFromBigEndian<quint16>(packet + 12))
  {
  case 0x0800: // IPv4/UDP（结合过滤器确认）
    self->udpReceiver(packet + 42, static_cast<int>(pkthdr->caplen) - 42);
    break;
  case 0x0806: // ARP
    self->sendARPReply(
        QByteArray(reinterpret_cast<const char *>(packet + 22), 6),
        qFromBigEndian<quint32>(packet + 28));
    break;
  default:
    break;
  }
}

// ============================================================
// udpReceiver — 在接收线程内被 pcapCallback 调用
// ============================================================
void DAQNPCapture::udpReceiver(const u_char *packet, const int length)
{
  using namespace AppConfig::UDPPacketConfig;

  if (receiveFlag_.load(std::memory_order_relaxed) == ReceiveFlag::None)
    return;
  if (length != udpPacketSize)
    return;

  const std::size_t offset =
      packetOfBuffer_ * static_cast<std::size_t>(udpPacketSize);
  std::memcpy(fftBuffer_ + offset, packet,
              static_cast<std::size_t>(udpPacketSize));
  ++packetOfBuffer_;

  if (packetOfBuffer_ < allSpecPacket)
    return;

  // 一帧完整 FFT 数据到齐
  appStatus_.setDAQReceiveStatus(static_cast<int>(fftID_), true);
  packetOfBuffer_ = 0;

  QString timeStem, fileStem;
  if (!sessionDir_.isEmpty())
  {
    timeStem = QDateTime::currentDateTime().toString(
        QStringLiteral("yyyyMMdd_HHmmss"));
    fileStem = QStringLiteral("%1_%2_%3")
                   .arg(timeStem)
                   .arg(cachedLongitude_, 0, 'f', 2)
                   .arg(cachedLatitude_, 0, 'f', 2);
  }

  const auto frame = std::make_shared<const QByteArray>(
      reinterpret_cast<const char *>(fftBuffer_),
      static_cast<int>(allSpecByte));

  emit oneFFTReceived(frame, sessionDir_, fileStem, timeStem, cachedLongitude_,
                      cachedLatitude_);
  ++fftID_;

  if (receiveFlag_.load(std::memory_order_relaxed) == ReceiveFlag::OneShot)
    emit receiveFinished(); // 跨线程：Qt 排队到主线程
  else
    emit receiveNeedRestart(); // 跨线程：Qt 排队到主线程
}
