#include "PTZStaticToolkit.h"
#include <cmath>
#include <numeric>

quint16 PTZStaticToolkit::Longitude2Code(const double longitude)
{
    return static_cast<quint16>(std::lround(longitude * 100.0)) % 36000;
}

quint16 PTZStaticToolkit::Latitude2Code(const double latitude)
{
    return 36000 - static_cast<quint16>(std::lround(latitude * 100.0)) % 36000;
}

double PTZStaticToolkit::Code2Longitude(const quint16 code)
{
    return code % 36000 / 100.0;
}

double PTZStaticToolkit::Code2Latitude(const quint16 code)
{
    int latitude = 36000 - static_cast<int>(code);
    if (latitude < -18000)
    {
        latitude += 36000;
    }
    else if (latitude >= 18000)
    {
        latitude -= 36000;
    }
    return latitude / 100.0;
}

// ── 方向名 ──────────────────────────────────────────────────
QString PTZStaticToolkit::directionName(const Direction dir)
{
    static const QMap<Direction, QString> m = {
        {Up, QStringLiteral("上")},
        {RightUp, QStringLiteral("右上")},
        {Right, QStringLiteral("右")},
        {RightDown, QStringLiteral("右下")},
        {Down, QStringLiteral("下")},
        {LeftDown, QStringLiteral("左下")},
        {Left, QStringLiteral("左")},
        {LeftUp, QStringLiteral("左上")},
    };
    return m.value(dir);
}

// ── 协议包构造 ──────────────────────────────────────────────
static QByteArray makePelco(quint8 cmd1, quint8 cmd2, quint8 d1 = 0, quint8 d2 = 0)
{
    quint8 b[7] = {0xff, 0x01, 0x00, cmd1, cmd2, d1, d2};
    b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
    return {reinterpret_cast<const char *>(b), 7};
}

QByteArray PTZStaticToolkit::buildPresetting(const quint8 preset, const bool setFlag)
{
    return makePelco(setFlag ? 0x03 : 0x07, 0x00, preset, 0);
}
QByteArray PTZStaticToolkit::buildAngleRunLongitude(const double lon)
{
    const quint16 c = Longitude2Code(lon);
    return makePelco(0x4b, 0x00, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
}
QByteArray PTZStaticToolkit::buildAngleRunLatitude(const double lat)
{
    const quint16 c = Latitude2Code(lat);
    return makePelco(0x4d, 0x00, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
}
QByteArray PTZStaticToolkit::buildDirecRun(const Direction dir, const quint8 hSpeed, const quint8 vSpeed)
{
    return makePelco(static_cast<quint8>(dir), hSpeed, vSpeed, 0);
}
QByteArray PTZStaticToolkit::buildQueryLongitude() { return makePelco(0x51, 0x00, 0x00, 0x52); }
QByteArray PTZStaticToolkit::buildQueryLatitude() { return makePelco(0x53, 0x00, 0x00, 0x54); }
QByteArray PTZStaticToolkit::buildStop() { return makePelco(0x00, 0x00, 0x00, 0x01); }
