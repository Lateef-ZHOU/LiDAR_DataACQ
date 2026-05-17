#pragma once
#include <pcap.h>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <memory>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "Params/ListForComboBox.h"

struct RunPlan;
class DAQStaticToolkit;

// ============================================================
// DAQDevice — 数采设备（pcap I/O + SPEC 帧组装）
//
// 合并原 DAQConnection + DAQPacketReceiver。
// QThread 运行 pcap_loop，内部组装 SPEC 帧后发出 oneSPECReceived。
// ============================================================
class DAQDevice : public QThread {
    Q_OBJECT public:
    explicit DAQDevice(const AppStatusBar &appStatus, QObject *parent = nullptr);
    ~DAQDevice() override;

    bool connectToDevice(const NetworkInterfaceInfo &ifaceInfo, quint32 hostIPv4, quint16 hostPort,
                         quint32 deviceIPv4, quint16 devicePort);
    void disconnectFromDevice();
    [[nodiscard]] bool rawSend(const QByteArray &payload) const;

    bool startReceive(const std::shared_ptr<RunPlan> &plan);
    void stopReceive();

signals:
    void oneSPECReceived(std::shared_ptr<RunPlan> plan);
    void receiveFinished(std::shared_ptr<RunPlan> plan);
    void connectionLost();
    void connectionError();

protected:
    void run() override;

private:
    void stop();
    bool openIface(const NetworkInterfaceInfo &ifaceInfo, quint32 hostIPv4, quint16 hostPort,
                   quint32 deviceIPv4, quint16 devicePort);
    bool setFilter(quint32 hostIPv4, quint16 hostPort, quint32 deviceIPv4, quint16 devicePort);
    void closeIface();
    void resetFilter();
    bool sendRecvRequest() const;
    static void pcapCallback(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet);

    void onUdpPacket(const std::shared_ptr<const QByteArray> &data);
    void onSpecReceived();
    bool restartReceive();

    // ── pcap 连接 ──────────────────
    pcap_t *pcapHandle_ = nullptr;
    bool filterSet_ = false;
    NetworkInterfaceInfo cachedIfaceInfo_;
    quint32 cachedHostIPv4_{}, cachedDeviceIPv4_{};
    quint16 cachedHostPort_{}, cachedDevicePort_{};
    const AppStatusBar &appStatus_;

    // ── SPEC 接收状态 ─────────────
    QTimer receiveTimer_;
    quint32 packetOfBuffer_ = 0;
    quint32 specID_ = 0;
    quint8 specBuffer_[AppConfig::UDPPacketConfig::allSpecByte] = {};
    std::shared_ptr<RunPlan> cachedPlan_;
};
