#pragma once
#include <memory>
#include <optional>
#include <pcap.h>
#include <QThread>
#include <QTimer>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "Params/ListForComboBox.h"
#include "RUNManager/RunPlan.h"

class PlanToken;
class DAQStaticToolkit;

class DAQDevice : public QThread {
    Q_OBJECT
public:
    explicit DAQDevice(const AppStatusBar &appStatus, QObject *parent = nullptr);
    ~DAQDevice() override;

    bool connectToDevice(const NetworkInterfaceInfo &ifaceInfo, quint32 hostIPv4, quint16 hostPort,
                         quint32 deviceIPv4, quint16 devicePort);
    void disconnectFromDevice();
    [[nodiscard]] bool rawSend(const QByteArray &payload) const;

    [[nodiscard]] bool tryLock(std::shared_ptr<const PlanToken> token);
    void release(const std::shared_ptr<const PlanToken> &token);
    bool startReceive(DAQRunPlan plan);
    void stopReceive(std::shared_ptr<const PlanToken> token);

signals:
    void oneSPECReceived(DAQResult result);
    void receiveFinished(DAQRunPlan plan);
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
    void onSpecReceived(DAQResult);
    bool restartReceive();

    void doStopReceive();
    void doRelease();

    pcap_t *pcapHandle_ = nullptr;
    bool filterSet_ = false;
    NetworkInterfaceInfo cachedIfaceInfo_;
    quint32 cachedHostIPv4_{}, cachedDeviceIPv4_{};
    quint16 cachedHostPort_{}, cachedDevicePort_{};
    const AppStatusBar &appStatus_;

    QTimer receiveTimer_;
    quint32 packetOfBuffer_ = 0;
    quint32 specID_ = 0;
    quint8 specBuffer_[AppConfig::UDPPacketConfig::allSpecByte] = {};

    std::shared_ptr<const PlanToken> cachedToken_;
    QMetaObject::Connection tokenConnection_;
    std::optional<DAQRunPlan> cachedPlan_;
};
