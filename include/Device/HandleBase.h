#pragma once
#include <atomic>
#include <memory>
#include <QList>
#include <QThread>
#include <QSerialPort>
#include <pcap.h>
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Protocol/DAQNet.h"
#include "Protocol/PelcoD.h"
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
//   doLoop(session_)                 → 阻塞循环（数据走 DataCallback 透传给 Session）
//   doDisconnect(std::move(session_))→ 清理会话，session_ 置空
//
// HandleBase 构造时注入 AppStatusBar 引用（protected），派生类可通过
// statusBar_ 向 UI 推送状态信息。数据回调走 C 风格 (fn, user)，
// 因为下游 Session 层（pcap_loop / QSerialPort）本身就要 C 函数指针，
// 透传到底避免虚分派开销 + 中间层包装。连接变更走"虚信号"
// （HandleBase 纯虚 → 派生 Q_OBJECT 用 signals: ... override 接），
// 低频事件可以走 Qt 路径。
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

    // const 化是为了让上层 (DeviceBase / DeviceManager) 暴露 const ref 即可
    // 提供完整 API，外部无需再写一层 pass-through。
    // 撒谎的局部：QThread::start() / wait() 与 doBreakLoop 都是非 const，
    // 在入口处一次性 const_cast 自己；mutable 仅落在确实需要写的两个成员上。
    void connectToDevice(const ParamT &params) const
    {
        auto *self = const_cast<HandleBase *>(this);
        if (session_ && this->params(session_) != params)
        {
            self->doBreakLoop(session_);
            self->wait();
        }
        if (!session_)
        {
            params_ = params;
            self->start();
        }
    }

    void disconnectFromDevice() const
    {
        auto *self = const_cast<HandleBase *>(this);
        stopRequested_ = true;
        if (session_)
            self->doBreakLoop(session_);
        self->wait();
    }

    [[nodiscard]] bool isOpen() const { return session_ != nullptr; }

    bool send(const QByteArray &data) const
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
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        for (const auto &cmd : commands)
            if (!doSend(session_, cmd))
                return false;
        return true;
    }

    // ── 连接状态变更（"虚信号"风格）──────────────────────
    // 派生类（SerialHandle / PcapHandle）用 `signals: ... override`
    // 把这个纯虚改成 Qt 信号 —— moc 生成的 signal body 即虚函数实现，
    // 虚分派到那个 body 即触发 emit。HandleBase 不需要 Q_OBJECT，
    // 模板基类也没法 Q_OBJECT。
    //
    // 触发点：HandleBase::run() —— "设备连接成功" 之前发 true，
    //         "设备连接断开" 之后发 false。worker 线程上下文 emit，
    //         Qt 的 AutoConnection 跨线程自动 queued 到接收方。
    //         透明的内部重连周期不上报（连接仍在维持中）。
    virtual void connectionChanged(bool connected) = 0;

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
        connectionChanged(true);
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
        connectionChanged(false);
        doDisconnect(std::move(session_));
    }

private:
    virtual std::unique_ptr<SessionT> doConnect(const ParamT &params) = 0;

    virtual bool doLoop(const std::unique_ptr<SessionT> &session) = 0;

    virtual void doDisconnect(std::unique_ptr<SessionT> session) = 0;

    virtual ParamT params(const std::unique_ptr<SessionT> &session) const = 0;

    virtual bool doSend(const std::unique_ptr<SessionT> &session, const QByteArray &data) const = 0;

    virtual void doBreakLoop(const std::unique_ptr<SessionT> &session) = 0;

    std::unique_ptr<SessionT> session_;
    // 仅这两个成员需要 mutable：
    //   · params_ 在 const connectToDevice 里被覆写
    //   · stopRequested_ 在 const disconnectFromDevice 里被置 true
    // session_ 只在非 const 的 run() / 构造里写，无需 mutable。
    mutable ParamT params_;
    mutable std::atomic<bool> stopRequested_{false};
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

    // [1] 平台 I/O 入口：tryExtractFrame 全权管理 QIODevice cursor
    //     (read 扫 sync / peek 余 6 字节 / 校验通过 skip(6))
    //     未消费字节自然留在 QSerialPort 缓冲，跨 readyRead 自动续传
    void onReadyRead()
    {
        while (auto raw = PelcoD::tryExtractFrame(this))
        {
            onFrame(PelcoD::parseFields(*raw));
        }
    }

    // [2] 协议 dispatch 中心：完整帧 → 状态更新 → 上传
    //     dispatch 按 type；维护 angle_[4] 滑窗（cur/prev 经纬度）；
    //     仅经纬度类型上传，其余类型本地丢弃。
    void onFrame(const PelcoD::ExtractedFrame &f)
    {
        switch (f.type)
        {
        case PelcoD::FrameType::Longitude:
            angle_[2] = angle_[0];
            angle_[0] = PelcoD::Code2Longitude(f.code);
            break;
        case PelcoD::FrameType::Latitude:
            angle_[3] = angle_[1];
            angle_[1] = PelcoD::Code2Latitude(f.code);
            break;
        default:
            return; // 未知 type，丢弃
        }
        // [3] 上传给 Handle（通过 C 风格回调）
        callback_(user_, QByteArray::fromRawData(reinterpret_cast<const char *>(angle_), sizeof(angle_)));
    }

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

    // [1] 平台 I/O 入口：pcap_loop 回调签名适配 → 委托 onFrame
    //     pcap 已交付完整以太网帧，无需 [byte→frame] 这一步。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        auto *self = reinterpret_cast<PcapSession *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        self->onFrame(packet, static_cast<int>(pkthdr->caplen));
    }

    // [2] 协议 dispatch 中心：完整帧 → 类型分派
    //     · IPv4: 剥头后 [3] 上传
    //     · ARP : 本地状态自决，立即回复，不上传
    //     · 其他: 丢弃
    void onFrame(const unsigned char *packet, const int caplen)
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
    // 虚信号：override HandleBase::connectionChanged 纯虚。moc 生成的
    // signal body 即虚函数实现，HandleBase::run() 的虚调用直接 emit。
    void connectionChanged(bool connected) override;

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
        statusBar_.setPTZSerialStatus(params(s).portName);
        const auto conn = s->onDataReceived(onDataCallback_, onDataUser_);
        const int ret = exec();
        disconnect(conn);
        statusBar_.resetPTZSerialStatus();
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
