#pragma once

#include "Cdsp.h"
#include <QByteArray>
#include <QJsonObject>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace NativeWorkbench {

inline SpectrumMetadata spectrumMetadata(const QJsonObject &object)
{
    SpectrumMetadata data{};
    const auto id = object.value("sessionId").toString().toLatin1();
    if (id.size() != 32) throw std::invalid_argument("invalid CDSP session");
    for (const auto ch : id)
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')))
            throw std::invalid_argument("invalid CDSP session");
    const auto session = QByteArray::fromHex(id);
    for (size_t i = 0; i < data.session.size(); ++i)
        data.session[i] = static_cast<std::byte>(static_cast<unsigned char>(session.at(qsizetype(i))));
    bool seqOk = false;
    data.sequence = object.value("frameSeq").toString().toULongLong(&seqOk);
    const auto time = object.value("frameTimeMs");
    bool timeOk = false;
    if (time.isString()) data.timeMs = time.toString().toLongLong(&timeOk);
    else if (time.isDouble()) {
        constexpr auto invalid = std::numeric_limits<qint64>::min();
        data.timeMs = time.toInteger(invalid);
        timeOk = data.timeMs != invalid;
    }
    const auto seconds = object.value("accumSec").toInt(-1);
    if (!seqOk || !timeOk || seconds < 1 || seconds > 0xffff || !object.value("sync").isBool())
        throw std::invalid_argument("invalid CDSP timing metadata");
    data.accumulationSeconds = static_cast<unsigned>(seconds);
    data.sync = object.value("sync").toBool();
    const auto pose = object.value("pose");
    if (pose.isObject()) {
        const auto coords = pose.toObject();
        const auto invalid = std::numeric_limits<double>::quiet_NaN();
        data.pose = WorldAngles{coords.value("azimuthDeg").toDouble(invalid),
                                coords.value("elevationDeg").toDouble(invalid)};
    } else if (!pose.isNull()) throw std::invalid_argument("invalid CDSP pose");
    return data;
}

} // namespace NativeWorkbench
