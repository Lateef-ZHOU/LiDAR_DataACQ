#pragma once
#include <functional>
#include <memory>
#include <numeric>
#include <QThread>
#include <QSerialPort>
#include <QtEndian>
#include <pcap.h>
#include "DAQ/DAQStaticToolkit.h"
#include "PTZ/PTZStaticToolkit.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"

// ============================================================
// HandleBase<HandleT, ParamT> — 设备句柄模板基类
//
// 子类实现 doConnect / doLoop / doBreak / doDisconnect。
//
// 连接流程：connectToDevice → start → run → doConnect → (true) → doLoop → doDisconnect
// 断联流程：disconnectFromDevice → doBreak → wait
// ============================================================
template<typename HandleT, typename ParamT> class HandleBase : public QThread {
public:
    explicit HandleBase(ParamT params) : params_(std::move(params)) {}

    void setDataCallback(std::function<void(const QByteArray &)> cb) { dataCallback_ = std::move(cb); }

    void connectToDevice() { // [主线程]
        start();
    }

    void disconnectFromDevice() { // [主线程]
        doBreak(cachedHandle_);
        wait();
    }

    bool send(const QByteArray &data) { // [主线程]
        if (!cachedHandle_) { return false; }
        return doSend(data, cachedHandle_);
    }

    virtual QByteArray filter(const QByteArray &raw) = 0; // [run 线程]

protected:
    void run() override { // [run 线程]
        cachedHandle_ = doConnect();
        if (!cachedHandle_) { return; }
        doLoop(cachedHandle_, dataCallback_);
        doDisconnect(std::move(cachedHandle_));
    }

    const ParamT params_;

private:
    virtual std::unique_ptr<HandleT> doConnect() = 0; // [run 线程]
    virtual bool doLoop(const std::unique_ptr<HandleT> &handle, std::function<void(const QByteArray &)> onData) = 0;

    // [run 线程]

    virtual bool doSend(const QByteArray &data, const std::unique_ptr<HandleT> &handle) = 0; // [主线程]
    virtual void doBreak(const std::unique_ptr<HandleT> &handle) = 0; // [主线程]
    virtual void doDisconnect(std::unique_ptr<HandleT> handle) = 0; // [run 线程]
    std::unique_ptr<HandleT> cachedHandle_;
    std::function<void(const QByteArray &)> dataCallback_;
};

// ============================================================
// PTZHandle — 云台串口句柄
// ============================================================
struct PTZParams {
    QString portName;
    QSerialPort::BaudRate baudRate = QSerialPort::Baud9600;
    QSerialPort::DataBits dataBits = QSerialPort::Data8;
    QSerialPort::StopBits stopBits = QSerialPort::OneStop;
    QSerialPort::Parity parity = QSerialPort::NoParity;
};

class PTZHandle : public HandleBase<QSerialPort, PTZParams> {
public:
    using HandleBase::HandleBase;

    QByteArray filter(const QByteArray &raw) override { return raw; }

private:
    std::unique_ptr<QSerialPort> doConnect() override;

    bool doSend(const QByteArray &data, const std::unique_ptr<QSerialPort> &handle) override;

    bool doLoop(const std::unique_ptr<QSerialPort> &handle, std::function<void(const QByteArray &)> onData) override;

    void doBreak(const std::unique_ptr<QSerialPort> &handle) override;

    void doDisconnect(std::unique_ptr<QSerialPort> handle) override;
};

inline std::unique_ptr<QSerialPort> PTZHandle::doConnect() {
    auto port = std::make_unique<QSerialPort>(params_.portName);
    port->setBaudRate(params_.baudRate);
    port->setDataBits(params_.dataBits);
    port->setStopBits(params_.stopBits);
    port->setParity(params_.parity);
    if (!port->open(QSerialPort::ReadWrite)) return nullptr;
    return port;
}

inline bool PTZHandle::doLoop(const std::unique_ptr<QSerialPort> &handle,
                              const std::function<void(const QByteArray &)> onData) {
    QByteArray buffer;

    connect(handle.get(), &QSerialPort::readyRead, handle.get(), [&] {
        buffer.append(handle->readAll());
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
            onData(buffer.left(7));
            buffer.remove(0, 7);
        }
    }, Qt::DirectConnection);

    exec();
    return true;
}

inline void PTZHandle::doBreak(const std::unique_ptr<QSerialPort> &handle) {
    quit();
    wait();
}

inline void PTZHandle::doDisconnect(const std::unique_ptr<QSerialPort> handle) {
    handle->close();
    // handle destroyed by unique_ptr
}

inline bool PTZHandle::doSend(const QByteArray &data, const std::unique_ptr<QSerialPort> &handle) {
    bool ok = false;
    QMetaObject::invokeMethod(handle.get(), [&handle, &data,&ok] { ok = handle->write(data) != -1 && handle->flush(); },
                              Qt::BlockingQueuedConnection);
    return ok;
}

// ============================================================
// PcapHandle — pcap_t RAII 包装
// ============================================================
struct PcapHandle {
    pcap_t *ptr = nullptr;

    PcapHandle() = default;

    explicit PcapHandle(pcap_t *p) : ptr(p) {}

    ~PcapHandle() {
        if (!ptr) { return; }
        pcap_close(ptr);
    }

    PcapHandle(PcapHandle &&o) noexcept : ptr(o.ptr) { o.ptr = nullptr; }

    PcapHandle &operator=(PcapHandle &&o) noexcept {
        if (this != &o) {
            if (ptr) { pcap_close(ptr); }
            ptr = o.ptr;
            o.ptr = nullptr;
        }
        return *this;
    }

    Q_DISABLE_COPY(PcapHandle)
};

// ============================================================
// DAQHandle — 数采网口句柄
// ============================================================
struct DAQParams {
    NetworkInterfaceInfo ifaceInfo;
    quint32 hostIPv4 = 0;
    quint16 hostPort = 0;
    quint32 deviceIPv4 = 0;
    quint16 devicePort = 0;
};

class DAQHandle : public HandleBase<PcapHandle, DAQParams> {
public:
    using HandleBase::HandleBase;

    QByteArray filter(const QByteArray &raw) override { return raw; }

private:
    std::unique_ptr<PcapHandle> doConnect() override;

    bool doSend(const QByteArray &data, const std::unique_ptr<PcapHandle> &handle) override;

    bool doLoop(const std::unique_ptr<PcapHandle> &handle, std::function<void(const QByteArray &)> onData) override;

    void doBreak(const std::unique_ptr<PcapHandle> &handle) override;

    void doDisconnect(std::unique_ptr<PcapHandle> handle) override;
};

inline std::unique_ptr<PcapHandle> DAQHandle::doConnect() {
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *raw = pcap_open_live(params_.ifaceInfo.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!raw) return nullptr;
    auto handle = std::make_unique<PcapHandle>(raw); // RAII 接管，后续失败自动释放

    const QString filterStr = QStringLiteral(
                "(arp dst host %1 and arp[6:2] = 1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
            .
            arg(IPv4ParamForLineEdit::format(params_.hostIPv4), IntParamForLineEdit::format(params_.hostPort),
                IPv4ParamForLineEdit::format(params_.deviceIPv4), IntParamForLineEdit::format(params_.devicePort));

    bpf_program fcode{};
    if (pcap_compile(raw, &fcode, filterStr.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0) return nullptr;
    if (pcap_setfilter(raw, &fcode) < 0) {
        pcap_freecode(&fcode);
        return nullptr;
    }
    pcap_freecode(&fcode);
    return handle;
}

inline bool DAQHandle::doLoop(const std::unique_ptr<PcapHandle> &handle,
                              std::function<void(const QByteArray &)> onData) {
    struct Ctx {
        std::function<void(const QByteArray &)> cb;
        pcap_t *pcap;
        const DAQParams *params;
    } ctx{std::move(onData), handle->ptr, &params_};

    const int ret = pcap_loop(handle->ptr, -1, [](u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet) {
        if (pkthdr->caplen != pkthdr->len) return;
        const auto *c = reinterpret_cast<Ctx *>(user);
        switch (qFromBigEndian<quint16>(packet + 12)) {
            // fromRawData 是风险操作：QByteArray 不持有数据，仅引用 pcap 缓冲区。
            // 但此处安全——onData 回调同步执行完毕后才返回，pcap 在此期间保持缓冲有效。
            // 这是当前同步架构下最优路径：零构造拷贝，唯一一次拷贝发生在 feedData 内部。
            case 0x0800: c->cb(QByteArray::fromRawData(
                    reinterpret_cast<const char *>(packet + 42),
                    static_cast<int>(pkthdr->caplen) - 42));
                break;
            case 0x0806: {
                const auto arp = DAQStaticToolkit::buildARPPacket(
                    c->params->ifaceInfo.macAddress,
                    QByteArray(reinterpret_cast<const char *>(packet + 22), 6),
                    c->params->hostIPv4, qFromBigEndian<quint32>(packet + 28));
                pcap_sendpacket(c->pcap, reinterpret_cast<const u_char *>(arp.constData()),
                                static_cast<int>(arp.size()));
                break;
            }
            default: break;
        }
    }, reinterpret_cast<u_char *>(&ctx));

    return ret == -2; // pcap_breakloop 返回 -2
}

inline void DAQHandle::doBreak(const std::unique_ptr<PcapHandle> &handle) {
    if (handle->ptr) pcap_breakloop(handle->ptr);
}

inline void DAQHandle::doDisconnect(const std::unique_ptr<PcapHandle> handle) {
    if (!handle || handle->ptr) { return; }
    pcap_close(handle->ptr);
    // PcapHandle destructor calls pcap_close
}

inline bool DAQHandle::doSend(const QByteArray &data, const std::unique_ptr<PcapHandle> &handle) {
    const auto pkt = DAQStaticToolkit::buildUDPPacket(params_.ifaceInfo.macAddress, params_.ifaceInfo.macAddress,
                                                      params_.hostIPv4, params_.deviceIPv4, params_.hostPort,
                                                      params_.devicePort, data);
    return pcap_sendpacket(handle->ptr, reinterpret_cast<const u_char *>(pkt.constData()),
                           static_cast<int>(pkt.size())) == 0;
}
