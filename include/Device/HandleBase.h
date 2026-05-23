#pragma once
#include <functional>
#include <memory>
#include <numeric>
#include <QThread>
#include <QSerialPort>
#include <QtEndian>
#include <pcap.h>
#include "DAQ/DAQStaticToolkit.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"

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
//   doLoop(session_)                 → 阻塞循环（const ref，不持有所有权）
//   doDisconnect(std::move(session_))→ 清理会话，session_ 置空
//
// 注意：SerialSession 和 PcapSession 在这一层不可能完全平齐——
//   pcap 是同步阻塞模型，QSerialPort 是事件驱动非阻塞模型。
//   平齐由上层 HandleBase 子类通过 QThread 完成。
// ============================================================

// ============================================================
// PTZParams — 云台串口参数
// ============================================================
struct PTZParams {
    QString portName;
    QSerialPort::BaudRate baudRate = QSerialPort::Baud9600;
    QSerialPort::DataBits dataBits = QSerialPort::Data8;
    QSerialPort::StopBits stopBits = QSerialPort::OneStop;
    QSerialPort::Parity parity = QSerialPort::NoParity;
};

// ============================================================
// DAQParams — 数采参数
// ============================================================
struct DAQParams {
    NetworkInterfaceInfo ifaceInfo;
    quint32 hostIPv4 = 0;
    quint16 hostPort = 0;
    quint32 deviceIPv4 = 0;
    quint16 devicePort = 0;
};

// ============================================================
// HandleBase<SessionT> — QThread 子类，封装公共 I/O 接口
// ============================================================
template<typename SessionT> struct HandleBase : public QThread {
    Q_DISABLE_COPY(HandleBase)

    HandleBase() = default;

    ~HandleBase() override { wait(); }

    void setDataCallback(std::function<void(const QByteArray &)> cb) { dataCallback_ = std::move(cb); }

    void connectToDevice() { start(); }//修改QSerialPortHandle，推迟到connect时创建QSerialPort

    void disconnectFromDevice() {
        doBreakLoop(session_);
        wait();
    }

    virtual bool send(const QByteArray &data) const { return doSend(session_, data); }

protected:
    void run() final {
        session_ = doConnect();
        if (!session_) return;
        doLoop(session_);
        doDisconnect(std::move(session_));
    }

private:
    virtual std::unique_ptr<SessionT> doConnect() = 0;

    virtual void doLoop(const std::unique_ptr<SessionT> &session) const = 0;

    virtual void doDisconnect(std::unique_ptr<SessionT> session) = 0;

    virtual bool doSend(const std::unique_ptr<SessionT> &session, const QByteArray &data) const = 0;

    virtual void doBreakLoop(const std::unique_ptr<SessionT> &session) const = 0;

    std::unique_ptr<SessionT> session_;
    std::function<void(const QByteArray &)> dataCallback_;
};

// ============================================================
// SerialSession — 串口会话（private 继承 QSerialPort）
//
// PTZParams 注入 QSerialPort 基类，自身即设备句柄。
// Getter 从 QSerialPort 现场构建 PTZParams，不缓存。
// ============================================================
struct SerialSession : private QSerialPort {
    explicit SerialSession(const PTZParams &params) : QSerialPort(params.portName) {
        setBaudRate(params.baudRate);
        setDataBits(params.dataBits);
        setStopBits(params.stopBits);
        setParity(params.parity);
    }

    Q_DISABLE_COPY(SerialSession)

    [[nodiscard]] PTZParams params() const {
        return {portName(), static_cast<BaudRate>(baudRate()), dataBits(), stopBits(), parity()};
    }

    [[nodiscard]] bool isConnected() const { return isOpen(); }

    bool connectToDevice() {
        if (isConnected()) return true;
        return open(ReadWrite);
    }

    void disconnectFromDevice() {
        if (!isConnected()) return;
        close();
    }

    bool rawSend(const QByteArray &data) {
        if (!isConnected()) return false;
        return write(data) != -1 && flush();
    }

    [[nodiscard]] QSerialPort *asSerialPort() { return this; }
};

// ============================================================
// PcapSession — 数采会话，持有原始 pcap_t*
//
// pcap_t 是 C 不透明结构体，无法继承，由析构函数做 pcap_close。
// 与 SerialSession 不同：pcap_loop 是同步阻塞的，而 QSerialPort
// 是事件驱动的。这一差异由上层 HandleBase 子类通过 QThread 抹平。
// ============================================================
struct PcapSession {
    explicit PcapSession(DAQParams params) : params_(std::move(params)) {}

    ~PcapSession() { if (handle_) pcap_close(handle_); }

    Q_DISABLE_COPY(PcapSession)

    [[nodiscard]] const DAQParams &params() const { return params_; }

    [[nodiscard]] bool isConnected() const { return handle_ != nullptr; }

    bool connectToDevice() {
        if (isConnected()) return true;
        char errbuf[PCAP_ERRBUF_SIZE];
        handle_ = pcap_open_live(params_.ifaceInfo.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
        if (!handle_) return false;

        const QString filterStr = QStringLiteral(
                    "(arp dst host %1 and arp[6:2] = 1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
                .arg(IPv4ParamForLineEdit::format(params_.hostIPv4), IntParamForLineEdit::format(params_.hostPort),
                     IPv4ParamForLineEdit::format(params_.deviceIPv4), IntParamForLineEdit::format(params_.devicePort));

        bpf_program fcode{};
        if (pcap_compile(handle_, &fcode, filterStr.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0) {
            pcap_close(handle_);
            handle_ = nullptr;
            return false;
        }
        if (pcap_setfilter(handle_, &fcode) < 0) {
            pcap_freecode(&fcode);
            pcap_close(handle_);
            handle_ = nullptr;
            return false;
        }
        pcap_freecode(&fcode);
        return true;
    }

    void disconnectFromDevice() {
        if (!handle_) return;
        pcap_close(handle_);
        handle_ = nullptr;
    }

    void breakLoop() const {
        if (!handle_) return;
        pcap_breakloop(handle_);
    }

    void loop(const pcap_handler callback, u_char *user) const { pcap_loop(handle_, -1, callback, user); }

    void replayARP(const QByteArray &dstMAC, const quint32 dstIPv4) const {
        if (!isConnected()) return;
        const auto arp = DAQStaticToolkit::buildARPPacket(params_.ifaceInfo.macAddress, dstMAC, params_.hostIPv4,
                                                          dstIPv4);
        pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(arp.constData()), static_cast<int>(arp.size()));
    }

    bool rawSend(const QByteArray &data) const {
        if (!isConnected()) return false;
        const auto pkt = DAQStaticToolkit::buildUDPPacket(params_.ifaceInfo.macAddress, params_.ifaceInfo.macAddress,
                                                          params_.hostIPv4, params_.deviceIPv4, params_.hostPort,
                                                          params_.devicePort, data);
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(pkt.constData()),
                               static_cast<int>(pkt.size())) == 0;
    }

private:
    const DAQParams params_;
    pcap_t *handle_ = nullptr;
};

// ============================================================
// SerialHandle — QSerialPort 异步封装
// ============================================================
struct SerialHandle : HandleBase<SerialSession> {
    explicit SerialHandle(PTZParams params) : params_(std::move(params)) {}

    ~SerialHandle() override { disconnectFromDevice(); }

    bool send(const QByteArray &data) const override;

private:
    std::unique_ptr<SerialSession> doConnect() const override {
        auto s = std::make_unique<SerialSession>(params_);
        if (!s->connectToDevice()) return nullptr;
        return s;
    }

    void doLoop(const std::unique_ptr<SerialSession> &s) override {
        QByteArray buffer;
        connect(s->asSerialPort(), &QSerialPort::readyRead, s->asSerialPort(), [&] {
            buffer.append(s->readAll());
            while (buffer.size() >= 7) {
                const int start = buffer.indexOf('\xff');
                if (start < 0) {
                    buffer.clear();
                    break;
                }
                if (start > 0) buffer.remove(0, start);
                if (buffer.size() < 7) break;
                if (const auto sum = std::accumulate(buffer.cbegin() + 1, buffer.cbegin() + 6, 0u) & 0xff;
                    static_cast<quint8>(buffer[6]) != sum) {
                    buffer.remove(0, 1);
                    continue;
                }
                dataCallback_(buffer.left(7));
                buffer.remove(0, 7);
            }
        }, Qt::DirectConnection);
        exec();
    }

    void doDisconnect(std::unique_ptr<SerialSession> s) override { s->disconnectFromDevice(); }
    void doBreakLoop(const std::unique_ptr<SerialSession> & /*s*/) override { quit(); }
};

inline bool SerialHandle::send(const QByteArray &data) const {
    if (!session_ || !session_->isConnected()) return false;
    bool ok = false;
    QMetaObject::invokeMethod(session_->asSerialPort(), [&] { ok = session_->rawSend(data); },
                              Qt::BlockingQueuedConnection);
    return ok;
}

// ============================================================
// PcapHandle — pcap 异步封装
// ============================================================
struct PcapHandle : public HandleBase<PcapSession> {
    explicit PcapHandle(DAQParams params) : params_(std::move(params)) {}

    ~PcapHandle() override { disconnectFromDevice(); }

    bool send(const QByteArray &data) const override;

    const DAQParams &params() const { return params_; }

protected:
    std::unique_ptr<PcapSession> doConnect() override {
        auto s = std::make_unique<PcapSession>(params_);
        if (!s->connectToDevice()) return nullptr;
        return s;
    }

    void doLoop(const std::unique_ptr<PcapSession> &s) override {
        struct Ctx {
            PcapHandle *self;
        } ctx{this};
        s->loop([](u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet) {
            if (pkthdr->caplen != pkthdr->len) return;
            const auto *c = reinterpret_cast<Ctx *>(user);
            switch (qFromBigEndian<quint16>(packet + 12)) {
                // fromRawData 零拷贝引用 pcap 缓冲区，回调同步返回前缓冲有效
                case 0x0800: c->self->dataCallback_(QByteArray::fromRawData(
                        reinterpret_cast<const char *>(packet + 42), static_cast<int>(pkthdr->caplen) - 42));
                    break;
                case 0x0806: c->self->session_->replayARP(
                        QByteArray(reinterpret_cast<const char *>(packet + 22), 6),
                        qFromBigEndian<quint32>(packet + 28));
                    break;
                default: break;
            }
        }, reinterpret_cast<u_char *>(&ctx));
    }

    void doDisconnect(std::unique_ptr<PcapSession> s) override { s->disconnectFromDevice(); }
    void doBreakLoop(const std::unique_ptr<PcapSession> &s) override { s->breakLoop(); }

private:
    DAQParams params_;
};

inline bool PcapHandle::send(const QByteArray &data) const {
    if (!session_) return false;
    return session_->rawSend(data);
}
