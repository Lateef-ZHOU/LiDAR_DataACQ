#pragma once

#include <QDateTime>
#include <QThread>
#include <QTimer>
#include "AppConfig.h"
#include "AppStatusBar.h"
#include "DAQStaticToolkit.h"
#include "ListForComboBox.h"
#include "ParamForLineEdit.h"

// ============================================================
// DAQNPCapture — NPcap 抓包 / 发包线程
//
// V7 变化：
//   · 非单例，构造时接收 AppParamStore& 引用
//   · 移除对 DAQAggregation / StatusBarManager / PTZAggregation 单例的依赖
//   · PTZ 角度通过 updateAngles() 由外部推入，不再全局拉取
//   · startReceive(bool isLoop, int durationSec, ...) 接收本次发送的累积时间，
//     用于精确设置应答超时定时器（(durationSec + 2) × 1000 ms）
//   · OneSPECReceived 信号的角度参数由 quint16 改为 double（真实值，单位°）
// ============================================================
class DAQNPCapture : public QThread {
    Q_OBJECT public:
    explicit DAQNPCapture(const AppStatusBar &appStatus, QObject *parent);

    ~DAQNPCapture() override;

    // 设备连接服务
signals:
    void connectionLost();

public:
    [[nodiscard]] bool connectToDevice(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4,
                                       const quint16 &hostPort, const quint32 &deviceIPv4, const quint16 &devicePort);

    void disconnectFromDevice();

protected:
    void run() override;

    void stop();

private:
    [[nodiscard]] bool openIface(const NetworkInterfaceInfo &ifaceInfo, const quint32 &hostIPv4,
                                 const quint16 &hostPort, const quint32 &deviceIPv4, const quint16 &devicePort);

    [[nodiscard]] bool setFilter(const quint32 &hostIPv4, const quint16 &hostPort, const quint32 &deviceIPv4,
                                 const quint16 &devicePort);

    void closeIface();

    void resetFilter();

    void clearConnectiom();

private:
    pcap_t *pcapHandle_ = nullptr;
    bool filterSet_ = false;
    NetworkInterfaceInfo cachedIfaceInfo_;
    quint32 cachedHostIPv4_{};
    quint16 cachedHostPort_{};
    quint32 cachedDeviceIPv4_{};
    quint16 cachedDevicePort_{};

    // 参数配置服务
public:
    [[nodiscard]] bool sendParamsGain(const quint16 &gain) const;

    [[nodiscard]] bool sendParamsMaxValue(const quint16 &maxValue) const;

    [[nodiscard]] bool sendParamsDuration(const quint16 &durationSec) const;

    // 数据接受服务
signals:
    void receiveError();

    void oneSPECReceived(std::shared_ptr<const QByteArray> frame, const bool &saveDataFlag, const QString &sessionName,
                         const QDateTime &sessionTime, const QDateTime &specTime, const double &longitude,
                         const double &latitude);

public:
    enum class ReceiveFlag {
        None,
        OneShot,
        Always
    };

    [[nodiscard]] bool startReceiveTRY() const;

    [[nodiscard]] bool startReceive(const bool &isLoop, const bool &saveDataFlag, const int &durationSec,
                                    const QString &sessionName, const QDateTime &sessionTime, const double &longitude,
                                    const double &latitude);

    void stopReceive();

private:
    [[nodiscard]] bool restartReceiveTRY() const;

    [[nodiscard]] bool restartReceive();

    void specReceivedSlot();

    [[nodiscard]] bool sendRecvRequest(const quint16 &) const;

    void udpReceiver(const u_char *packet, int length);

    static void pcapCallback(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet);

private:
    std::atomic<ReceiveFlag> receiveFlag_{ReceiveFlag::None};
    quint32 packetOfBuffer_ = 0;
    quint32 specID_ = 0;
    quint8 specBuffer_[AppConfig::UDPPacketConfig::allSpecByte] = {};
    bool cachedSaveDataFlag_{};
    int cachedDurationSec_{};
    QString cachedSessionName_{};
    QDateTime cachedSessionTime_{};
    double cachedLongitude_ = 0.0;
    double cachedLatitude_ = 0.0;

    //看门狗定时器服务+状态栏句柄
private:
    QTimer receiveTimer_; // 单次触发；超时后重启接收（Loop 模式）
    const AppStatusBar &appStatus_;
};
