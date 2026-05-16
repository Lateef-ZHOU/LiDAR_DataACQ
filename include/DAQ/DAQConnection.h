#pragma once

#include <pcap.h>
#include <QThread>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "Params/ListForComboBox.h"

// ============================================================
// DAQConnection — 网络裸 I/O（pcap 线程）
//
// 职责：网卡打开/关闭、BPF 过滤器、ARP 自动应答、UDP 原始收发。
// 不涉及 DAQ 协议层逻辑。
// ============================================================
class DAQConnection : public QThread {
    Q_OBJECT public:
    explicit DAQConnection(const AppStatusBar &appStatus, QObject *parent);
    ~DAQConnection() override;

    bool connectToDevice(const NetworkInterfaceInfo &ifaceInfo, quint32 hostIPv4, quint16 hostPort,
                         quint32 deviceIPv4, quint16 devicePort);
    void disconnectFromDevice();

    [[nodiscard]] bool rawSend(const QByteArray &payload) const;

signals:
    void udpPacketReceived(const std::shared_ptr<const QByteArray> &data);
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
    static void pcapCallback(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet);

private:
    pcap_t *pcapHandle_ = nullptr;
    bool filterSet_ = false;
    NetworkInterfaceInfo cachedIfaceInfo_;
    quint32 cachedHostIPv4_{};
    quint16 cachedHostPort_{};
    quint32 cachedDeviceIPv4_{};
    quint16 cachedDevicePort_{};
    const AppStatusBar &appStatus_;
};
