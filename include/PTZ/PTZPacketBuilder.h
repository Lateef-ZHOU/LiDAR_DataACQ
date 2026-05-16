#pragma once

#include <QObject>

class PTZConnection;

// ============================================================
// PTZPacketBuilder — PTZ 协议包构造（Pelco-D）
//
// 持有 PTZConnection&，构建 7-byte 协议帧后通过 rawSend() 发出。
// ============================================================
class PTZPacketBuilder : public QObject {
    Q_OBJECT public:
    enum Direction : quint8 { Up = 0x08, RightUp = 0x0a, Right = 0x02, RightDown = 0x12,
                              Down = 0x10, LeftDown = 0x14, Left = 0x04, LeftUp = 0x0c };

    explicit PTZPacketBuilder(PTZConnection &connection);

    [[nodiscard]] static QString directionName(Direction dir);

    [[nodiscard]] bool sendPresetting(quint8 presetting, bool settingFlag) const;
    [[nodiscard]] bool startAngleRun(double longitude, double latitude) const;
    [[nodiscard]] bool startDirecRun(Direction direction, quint8 hSpeed, quint8 vSpeed) const;
    [[nodiscard]] bool queryLongitude() const;
    [[nodiscard]] bool queryLatitude() const;
    void stopRun() const;

private:
    PTZConnection &connection_;
};
