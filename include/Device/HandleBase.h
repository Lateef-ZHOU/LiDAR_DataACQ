#pragma once
#include <atomic>
#include <memory>
#include <numeric>
#include <QList>
#include <QThread>
#include <QSerialPort>
#include <QtEndian>
#include <pcap.h>
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "PTZ/PTZStaticToolkit.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// DataCallback — C 风格回调：静态函数 + void* user
// 避免 std::function 和 lambda 捕获的隐晦，生命周期完全透明
// ============================================================
using DataCallback = void (*)(void *user, const QByteArray &data);

// ============================================================
// HandleBase.h — 设备句柄（多线程异步 I/O 封装）
//
// 层级：
//   PTZParams / DAQParams                  — 不可变设备参数
//   SerialSession / PcapSession            — 设备 I/O 会话，封装底层句柄
//   HandleBase<SessionT>                   — QThread 异步封装
//     → SerialHandle / PcapHandle          — 具体设备句柄
//
// HandleBase::run() 为 final，通过所有权传递管理 Session 生命周期：
//   session_ = doConnect()           → 创建会话
//   doLoop(session_)                 → 阻塞循环（通过 dataCallback() 虚函数向上派发数据）
//   doDisconnect(std::move(session_))→ 清理会话，session_ 置空
//
// HandleBase 构造时注入 AppStatusBar 引用（protected），派生类可通过
// statusBar_ 向 UI 推送状态信息。dataCallback() 为 protected 虚函数，
// 默认空实现，由最终业务子类重写以接收设备数据。
//
// 注意：SerialSession 和 PcapSession 在这一层不可能完全平齐——
//   pcap 是同步阻塞模型，QSerialPort 是事件驱动非阻塞模型。
//   平齐由上层 HandleBase 子类通过 QThread 完成。
// ============================================================

// ============================================================
// PTZParams — 云台串口参数
// ============================================================
struct PTZParams
{
    QString portName;
    QSerialPort::BaudRate baudRate = QSerialPort::Baud9600;
    QSerialPort::DataBits dataBits = QSerialPort::Data8;
    QSerialPort::StopBits stopBits = QSerialPort::OneStop;
    QSerialPort::Parity parity = QSerialPort::NoParity;

    bool operator==(const PTZParams &o) const
    {
        return portName == o.portName && baudRate == o.baudRate && dataBits == o.dataBits && stopBits == o.stopBits &&
               parity == o.parity;
    }

    bool operator!=(const PTZParams &o) const { return !operator==(o); }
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
// HandleBase<SessionT> — QThread 子类，封装公共 I/O 接口
// ============================================================
template <typename SessionT, typename ParamT>
class HandleBase : public QThread
{
public:
    using ParamType = ParamT;
    Q_DISABLE_COPY(HandleBase)

public:
    explicit HandleBase(const AppStatusBar &statusBar,
                        DataCallback onData, void *onDataUser)
        : statusBar_(statusBar), onDataCallback_(onData), onDataUser_(onDataUser)
    {
    }

    ~HandleBase() override { wait(); }

    void connectToDevice(const ParamT &params)
    {
        if (session_ && this->params(session_) != params)
        {
            doBreakLoop(session_);
            wait();
        }
        if (!session_)
        {
            params_ = params;
            start();
        }
    }

    void disconnectFromDevice()
    {
        stopRequested_ = true;
        if (session_)
            doBreakLoop(session_);
        wait();
    }

    [[nodiscard]] bool isOpen() const { return session_ != nullptr; }

    virtual bool send(const QByteArray &data) const
    {
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return doSend(session_, data);
    }

    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!send(cmd))
                return false;
        return true;
    }

protected:
    const AppStatusBar &statusBar_;

    const DataCallback onDataCallback_;
    void *const onDataUser_;

    void run() final
    {
        session_ = doConnect(params_);
        if (!session_)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        statusBar_.showMessage("设备连接成功");
        stopRequested_ = false;
        for (int i = 1; session_; ++i)
        {
            if (doLoop(session_) || stopRequested_)
            {
                break;
            }
            statusBar_.showMessage(QString("设备异常断开，尝试第%1次重连...").arg(i));
            doDisconnect(std::move(session_));
            QThread::sleep(1);
            session_ = doConnect(params_);
        }
        statusBar_.showMessage("设备连接断开");
        doDisconnect(std::move(session_));
    }

    virtual void dataCallback(const QByteArray &data) {}

private:
    virtual std::unique_ptr<SessionT> doConnect(const ParamT &params) = 0;

    virtual bool doLoop(const std::unique_ptr<SessionT> &session) = 0;

    virtual void doDisconnect(std::unique_ptr<SessionT> session) = 0;

    virtual ParamT params(const std::unique_ptr<SessionT> &session) const = 0;

    virtual bool doSend(const std::unique_ptr<SessionT> &session, const QByteArray &data) const = 0;

    virtual void doBreakLoop(const std::unique_ptr<SessionT> &session) = 0;

    std::unique_ptr<SessionT> session_;
    ParamT params_;
    std::atomic<bool> stopRequested_{false};
};

// ============================================================
// SerialSession — 串口会话（public 继承 QSerialPort）
//
// IS-A QSerialPort：自身即为 worker 线程的事件锚点，无需额外 getter。
// onDataReceived 内部完成 7 字节帧解析，回调收到的是校验通过的完整帧。
// ============================================================
class SerialSession : public QSerialPort
{
    Q_DISABLE_COPY(SerialSession)

public:
    static std::unique_ptr<SerialSession> createSession(const PTZParams &params)
    {
        auto s = std::unique_ptr<SerialSession>(new SerialSession(params));
        if (!s->open(QIODevice::ReadWrite))
            return nullptr;
        return s;
    }

    [[nodiscard]] PTZParams params() const
    {
        return {portName(), static_cast<BaudRate>(baudRate()), dataBits(), stopBits(), parity()};
    }

    bool rawSend(const QByteArray &data) { return write(data) != -1 && flush(); }

    // 代理：监听 readyRead → 帧解析 → 回调角度数组（DirectConnection，同线程）
    QMetaObject::Connection onDataReceived(DataCallback callback, void *user)
    {
        callback_ = callback;
        user_ = user;
        return connect(this, &QIODevice::readyRead, this, &SerialSession::onReadyRead, Qt::DirectConnection);
    }

private:
    explicit SerialSession(const PTZParams &params) : QSerialPort(params.portName)
    {
        setBaudRate(params.baudRate);
        setDataBits(params.dataBits);
        setStopBits(params.stopBits);
        setParity(params.parity);
    }

    void onReadyRead()
    {
        buffer_.append(readAll());
        while (buffer_.size() >= 7)
        {
            const int start = buffer_.indexOf('\xff');
            if (start < 0)
            {
                buffer_.clear();
                break;
            }
            if (start > 0)
                buffer_.remove(0, start);
            if (buffer_.size() < 7)
                break;
            if (const auto sum = std::accumulate(buffer_.cbegin() + 1, buffer_.cbegin() + 6, 0u) & 0xff;
                static_cast<quint8>(buffer_[6]) != sum)
            {
                buffer_.remove(0, 1);
                continue;
            }
            // ── 角度解析（从 SerialDevice 移入 Session）──
            const auto type = static_cast<quint8>(buffer_[3]);
            const quint16 code = qFromBigEndian<quint16>(buffer_.constData() + 4);
            if (type == 0x59)
            {
                angle_[2] = angle_[0];
                angle_[0] = PTZStaticToolkit::Code2Longitude(code);
            }
            else if (type == 0x5b)
            {
                angle_[3] = angle_[1];
                angle_[1] = PTZStaticToolkit::Code2Latitude(code);
            }
            else
            {
                buffer_.remove(0, 7);
                continue;
            }
            callback_(user_, QByteArray::fromRawData(reinterpret_cast<const char *>(angle_), sizeof(angle_)));
            buffer_.remove(0, 7);
        }
    }

    QByteArray buffer_;
    DataCallback callback_ = nullptr;
    void *user_ = nullptr;
    double angle_[4] = {};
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
        const auto pkt = BuildUDPPacket(params_.ifaceInfo.macAddress, params_.ifaceInfo.macAddress,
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

    bool connectToDevice()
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

    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        auto *self = reinterpret_cast<PcapSession *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        switch (qFromBigEndian<quint16>(packet + 12))
        {
        // fromRawData 零拷贝引用 pcap 缓冲区，回调同步返回前缓冲有效
        case 0x0800:
            self->callback_(self->user_, QByteArray::fromRawData(
                                             reinterpret_cast<const char *>(packet + 42),
                                             static_cast<int>(pkthdr->caplen) - 42));
            break;
        case 0x0806:
            self->replayARP(
                QByteArray(reinterpret_cast<const char *>(packet + 22), 6),
                qFromBigEndian<quint32>(packet + 28));
            break;
        default:
            break;
        }
    }

    // ── 网络包构造（从 DAQStaticToolkit 移入）─────────

    [[nodiscard]] static QByteArray BuildUDPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 srcIPv4, const quint32 dstIPv4,
                                                   const quint16 srcPort, const quint16 dstPort,
                                                   const QByteArray &payload)
    {
        const int totalLen = 14 + 20 + 8 + static_cast<int>(payload.size());
        QByteArray packet(totalLen, 0);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        int off = 0;
        // 以太网头
        std::memcpy(d + off, dstMAC.constData(), 6);
        off += 6;
        std::memcpy(d + off, srcMAC.constData(), 6);
        off += 6;
        d[off++] = 0x08;
        d[off++] = 0x00;
        // IP 头
        const int ipStart = off;
        d[off++] = 0x45;
        d[off++] = 0x00;
        const quint16 ipTotalLen = 20 + 8 + static_cast<quint16>(payload.size());
        d[off++] = ipTotalLen >> 8 & 0xFF;
        d[off++] = ipTotalLen & 0xFF;
        d[off++] = 0x00;
        d[off++] = 0x01;
        d[off++] = 0x40;
        d[off++] = 0x00;
        d[off++] = 64;
        d[off++] = 17;
        const int ipCsumOff = off;
        d[off++] = 0x00;
        d[off++] = 0x00;
        d[off++] = srcIPv4 >> 24 & 0xFF;
        d[off++] = srcIPv4 >> 16 & 0xFF;
        d[off++] = srcIPv4 >> 8 & 0xFF;
        d[off++] = srcIPv4 & 0xFF;
        d[off++] = dstIPv4 >> 24 & 0xFF;
        d[off++] = dstIPv4 >> 16 & 0xFF;
        d[off++] = dstIPv4 >> 8 & 0xFF;
        d[off++] = dstIPv4 & 0xFF;
        const quint16 ipCsum = CalcIPChecksum(d + ipStart, 20);
        d[ipCsumOff] = ipCsum >> 8 & 0xFF;
        d[ipCsumOff + 1] = ipCsum & 0xFF;
        // UDP 头
        const int udpStart = off;
        d[off++] = srcPort >> 8 & 0xFF;
        d[off++] = srcPort & 0xFF;
        d[off++] = dstPort >> 8 & 0xFF;
        d[off++] = dstPort & 0xFF;
        const quint16 udpLen = 8 + static_cast<quint16>(payload.size());
        d[off++] = udpLen >> 8 & 0xFF;
        d[off++] = udpLen & 0xFF;
        const int udpCsumOff = off;
        d[off++] = 0x00;
        d[off++] = 0x00;
        std::memcpy(d + off, payload.constData(), payload.size());
        const quint16 udpCsum = CalcUDPChecksum(d + ipStart, d + udpStart, udpLen);
        d[udpCsumOff] = udpCsum >> 8 & 0xFF;
        d[udpCsumOff + 1] = udpCsum & 0xFF;
        return packet;
    }

    [[nodiscard]] static QByteArray BuildARPPacket(const QByteArray &srcMAC, const QByteArray &dstMAC,
                                                   const quint32 srcIPv4, const quint32 dstIPv4)
    {
        if (srcMAC.size() != 6 || dstMAC.size() != 6)
            return {};
        QByteArray packet(42, 0);
        auto *d = reinterpret_cast<unsigned char *>(packet.data());
        int off = 0;
        std::memcpy(d + off, dstMAC.constData(), 6);
        off += 6;
        std::memcpy(d + off, srcMAC.constData(), 6);
        off += 6;
        d[off++] = 0x08;
        d[off++] = 0x06;
        d[off++] = 0x00;
        d[off++] = 0x01;
        d[off++] = 0x08;
        d[off++] = 0x00;
        d[off++] = 0x06;
        d[off++] = 0x04;
        d[off++] = 0x00;
        d[off++] = 0x02;
        std::memcpy(d + off, srcMAC.constData(), 6);
        off += 6;
        d[off++] = srcIPv4 >> 24 & 0xFF;
        d[off++] = srcIPv4 >> 16 & 0xFF;
        d[off++] = srcIPv4 >> 8 & 0xFF;
        d[off++] = srcIPv4 & 0xFF;
        std::memcpy(d + off, dstMAC.constData(), 6);
        off += 6;
        d[off++] = dstIPv4 >> 24 & 0xFF;
        d[off++] = dstIPv4 >> 16 & 0xFF;
        d[off++] = dstIPv4 >> 8 & 0xFF;
        d[off] = dstIPv4 & 0xFF;
        return packet;
    }

    [[nodiscard]] static quint16 CalcIPChecksum(const unsigned char *data, const int length)
    {
        quint32 sum = 0;
        for (int i = 0; i < length; i += 2)
            sum += static_cast<quint16>(data[i]) << 8 | data[i + 1];
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }

    [[nodiscard]] static quint16 CalcUDPChecksum(const unsigned char *ipHeader, const unsigned char *udpPacket, const int udpLength)
    {
        quint32 sum = 0;
        sum += static_cast<quint16>(ipHeader[12]) << 8 | ipHeader[13];
        sum += static_cast<quint16>(ipHeader[14]) << 8 | ipHeader[15];
        sum += static_cast<quint16>(ipHeader[16]) << 8 | ipHeader[17];
        sum += static_cast<quint16>(ipHeader[18]) << 8 | ipHeader[19];
        sum += 17;
        sum += udpLength;
        for (int i = 0; i < udpLength - 1; i += 2)
            sum += static_cast<quint16>(udpPacket[i]) << 8 | udpPacket[i + 1];
        if (udpLength & 1)
            sum += static_cast<quint16>(udpPacket[udpLength - 1]) << 8;
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }

    void replayARP(const QByteArray &dstMAC, const quint32 dstIPv4) const
    {
        const auto arp = BuildARPPacket(params_.ifaceInfo.macAddress, dstMAC, params_.hostIPv4, dstIPv4);
        pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(arp.constData()), static_cast<int>(arp.size()));
    }

    const DAQParams params_;
    pcap_t *handle_ = nullptr;
    DataCallback callback_ = nullptr;
    void *user_ = nullptr;
};

// ============================================================
// SerialHandle — QSerialPort 异步封装
// ============================================================
class SerialHandle : public HandleBase<SerialSession, PTZParams>
{
    Q_OBJECT

public:
    explicit SerialHandle(const AppStatusBar &statusBar,
                          DataCallback onData, void *onDataUser)
        : HandleBase(statusBar, onData, onDataUser)
    {
    }

    ~SerialHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged();

private:
    std::unique_ptr<SerialSession> doConnect(const PTZParams &params) override
    {
        return SerialSession::createSession(params);
    }

    PTZParams params(const std::unique_ptr<SerialSession> &session) const override { return session->params(); }

    bool doLoop(const std::unique_ptr<SerialSession> &s) override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        emit connectionChanged();
        statusBar_.setPTZSerialStatus(params(s).portName);
        const auto conn = s->onDataReceived(onDataCallback_, onDataUser_);
        const int ret = exec();
        disconnect(conn);
        statusBar_.resetPTZSerialStatus();
        emit connectionChanged();
        return ret == 0;
    }

    void doDisconnect(std::unique_ptr<SerialSession>) override {}
    void doBreakLoop(const std::unique_ptr<SerialSession> & /*s*/) override { quit(); }

    bool doSend(const std::unique_ptr<SerialSession> &session, const QByteArray &data) const override
    {
        bool ok = false;
        QMetaObject::invokeMethod(session.get(), [&]
                                  { ok = session->rawSend(data); }, Qt::BlockingQueuedConnection);
        return ok;
    }
};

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
    void connectionChanged();

protected:
    bool doLoop(const std::unique_ptr<PcapSession> &s) override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        emit connectionChanged();
        const DAQParams &p = params(s);
        statusBar_.setDAQNetworkStatus(p.ifaceInfo.friendlyName, IPv4ParamForLineEdit::format(p.hostIPv4), IntParamForLineEdit::format(p.hostPort),
                                       IPv4ParamForLineEdit::format(p.deviceIPv4), IntParamForLineEdit::format(p.devicePort));

        const int ret = s->startLoop(onDataCallback_, onDataUser_);
        statusBar_.resetDAQNetworkStatus();
        emit connectionChanged();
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
