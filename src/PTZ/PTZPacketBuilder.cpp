#include "PTZPacketBuilder.h"
#include <numeric>
#include "PTZConnection.h"
#include "PTZStaticToolkit.h"

PTZPacketBuilder::PTZPacketBuilder(PTZConnection &connection) : QObject(nullptr), connection_(connection) {}

QString PTZPacketBuilder::directionName(const Direction dir) {
    static const QMap<Direction, QString> map = {
        {Up, QStringLiteral("上")},       {RightUp, QStringLiteral("右上")},
        {Right, QStringLiteral("右")},    {RightDown, QStringLiteral("右下")},
        {Down, QStringLiteral("下")},     {LeftDown, QStringLiteral("左下")},
        {Left, QStringLiteral("左")},     {LeftUp, QStringLiteral("左上")},
    };
    return map.value(dir);
}

bool PTZPacketBuilder::sendPresetting(const quint8 presetting, const bool settingFlag) const {
    quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x00, 0x00};
    byteArray[3] = settingFlag ? 0x03 : 0x07;
    byteArray[5] = presetting;
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    return connection_.rawSend(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
}

bool PTZPacketBuilder::startAngleRun(const double longitude, const double latitude) const {
    quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x4b};
    const quint16 longitudeCode = PTZStaticToolkit::Longitude2Code(longitude);
    byteArray[4] = static_cast<quint8>(longitudeCode >> 8 & 0xff);
    byteArray[5] = static_cast<quint8>(longitudeCode & 0xff);
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    if (!connection_.rawSend(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)))) return false;

    byteArray[3] = 0x4d;
    const quint16 latitudeCode = PTZStaticToolkit::Latitude2Code(latitude);
    byteArray[4] = static_cast<quint8>(latitudeCode >> 8 & 0xff);
    byteArray[5] = static_cast<quint8>(latitudeCode & 0xff);
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    return connection_.rawSend(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
}

bool PTZPacketBuilder::startDirecRun(const Direction direction, const quint8 hSpeed, const quint8 vSpeed) const {
    quint8 byteArray[7] = {0xff, 0x01, 0x00, static_cast<quint8>(direction), hSpeed, vSpeed};
    byteArray[6] = std::accumulate(byteArray + 1, byteArray + 6, 0u) & 0xff;
    return connection_.rawSend(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
}

bool PTZPacketBuilder::queryLongitude() const {
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x51, 0x00, 0x00, 0x52};
    return connection_.rawSend(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
}

bool PTZPacketBuilder::queryLatitude() const {
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x53, 0x00, 0x00, 0x54};
    return connection_.rawSend(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
}

void PTZPacketBuilder::stopRun() const {
    const quint8 byteArray[7] = {0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x01};
    connection_.rawSend(QByteArray(reinterpret_cast<const char *>(byteArray), sizeof(byteArray)));
}
