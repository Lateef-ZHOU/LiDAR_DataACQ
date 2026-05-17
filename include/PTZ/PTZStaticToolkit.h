#pragma once
#include <QByteArray>
#include <QMap>
#include <QString>
#include <QtGlobal>

// ============================================================
// PTZStaticToolkit — 纯静态 PTZ 工具（角度编解码 + 协议包构造）
// ============================================================
class PTZStaticToolkit {
public:
    PTZStaticToolkit() = delete;
    ~PTZStaticToolkit() = delete;

    enum Direction : quint8 { Up = 0x08, RightUp = 0x0a, Right = 0x02, RightDown = 0x12,
                              Down = 0x10, LeftDown = 0x14, Left = 0x04, LeftUp = 0x0c };

    [[nodiscard]] static quint16 Longitude2Code(double longitude);
    [[nodiscard]] static quint16 Latitude2Code(double latitude);
    [[nodiscard]] static double Code2Longitude(quint16 code);
    [[nodiscard]] static double Code2Latitude(quint16 code);
    [[nodiscard]] static QString directionName(Direction dir);

    // ── 协议包构造（静态，返回 QByteArray）───────────────────────
    [[nodiscard]] static QByteArray buildPresetting(quint8 preset, bool setFlag);
    [[nodiscard]] static QByteArray buildAngleRunLongitude(double lon);
    [[nodiscard]] static QByteArray buildAngleRunLatitude(double lat);
    [[nodiscard]] static QByteArray buildDirecRun(Direction dir, quint8 hSpeed, quint8 vSpeed);
    [[nodiscard]] static QByteArray buildQueryLongitude();
    [[nodiscard]] static QByteArray buildQueryLatitude();
    [[nodiscard]] static QByteArray buildStop();
};
