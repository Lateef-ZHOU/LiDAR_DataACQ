#pragma once

#include <QObject>
#include <atomic>
#include "AppConfig.h"

class PTZConnection;

// ============================================================
// PTZPacketReceiver — 串口帧内容解析 + 角度到达检测
//
// 连接 PTZConnection::frameReceived，解析 Pelco-D 帧内容，
// 检测角度到达时发出 angleRunFinished。
// ============================================================
class PTZPacketReceiver : public QObject {
    Q_OBJECT public:
    explicit PTZPacketReceiver(PTZConnection &connection, QObject *parent = nullptr);

    [[nodiscard]] double getLongitude() const { return realLongitude_; }
    [[nodiscard]] double getLatitude() const { return realLatitude_; }

    void setAngleTarget(double longitude, double latitude);
    void setDirecRun();
    void stopRun();

signals:
    void angleRunFinished(double longitude, double latitude);
    void positionUpdated(double longitude, double latitude);

private slots:
    void onFrameReceived(const QByteArray &frame);

private:
    PTZConnection &connection_;

    enum class RunState { Stop, AngleRunning, DirecRunning };
    std::atomic<RunState> runState_{RunState::Stop};
    double targetLongitude_ = 0.0;
    double targetLatitude_ = 0.0;
    double realLongitude_ = 0.0;
    double realLatitude_ = 0.0;
    double lastLongitude_ = 0.0;
    double lastLatitude_ = 0.0;
};
