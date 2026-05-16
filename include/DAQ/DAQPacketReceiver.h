#pragma once

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <memory>
#include "AppConfig.h"

class DAQConnection;

// ============================================================
// DAQPacketReceiver — UDP 数据接收 + SPEC 帧组装 + 状态机
//
// 连接 DAQConnection::udpPacketReceived，组装完整 SPEC 帧后
// 发出 oneSPECReceived。管理接收启停与看门狗定时器。
// ============================================================
class DAQPacketReceiver : public QObject {
    Q_OBJECT public:
    explicit DAQPacketReceiver(DAQConnection &connection, QObject *parent = nullptr);
    ~DAQPacketReceiver() override;

    [[nodiscard]] bool startReceiveTRY() const;
    bool startReceive(bool isLoop, bool saveDataFlag, int durationSec,
                      const QString &sessionName, const QDateTime &sessionTime,
                      double longitude, double latitude);
    void stopReceive();

signals:
    void oneSPECReceived(std::shared_ptr<const QByteArray> frame, bool saveDataFlag, const QString &sessionName,
                         const QDateTime &sessionTime, const QDateTime &specTime, double longitude, double latitude);
    void receiveFinished();
    void specFrameReceived(int specID, bool received);

private slots:
    void onUdpPacket(std::shared_ptr<const QByteArray> data);
    void onSpecReceived();
    void restartReceive();

private:
    [[nodiscard]] bool restartReceiveTRY() const;

    DAQConnection &connection_;

    enum class ReceiveFlag { None, OneShot, Always };
    std::atomic<ReceiveFlag> receiveFlag_{ReceiveFlag::None};
    QTimer receiveTimer_;
    quint32 packetOfBuffer_ = 0;
    quint32 specID_ = 0;
    quint8 specBuffer_[AppConfig::UDPPacketConfig::allSpecByte] = {};

    bool cachedSaveDataFlag_{};
    int cachedDurationSec_{};
    QString cachedSessionName_;
    QDateTime cachedSessionTime_;
    double cachedLongitude_ = 0.0;
    double cachedLatitude_ = 0.0;
};
