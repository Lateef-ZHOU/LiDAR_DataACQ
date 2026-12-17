#pragma once

#include <Lidar/UI/WSCore.h>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>
#include <QStringList>
#include <json/reader.h>
#include <json/writer.h>
#include <algorithm>
#include <chrono>
#include <utility>
#include <limits>
#include <map>
#include <stdexcept>

namespace NativeWorkbench {

inline Json::Value gimbalToWire(const QJsonObject &object)
{
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    Json::CharReaderBuilder builder;
    std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    Json::Value value;
    if (!reader->parse(bytes.constData(), bytes.constData() + bytes.size(), &value, nullptr))
        throw std::logic_error("cannot encode gimbal JSON");
    return value;
}

inline QJsonObject gimbalState(QJsonObject device, QJsonValue mounting)
{
    device.insert("mounting", std::move(mounting));
    return {{"type", "controlState"}, {"control", device}};
}

inline QJsonObject gimbalResult(const QJsonValue &requestId, const QString &problem)
{
    return {{"type", "gimbalResult"}, {"requestId", requestId},
            {"ok", problem.isEmpty()}, {"message", problem}};
}

// Owns request validation, reply correlation and back-pressure for every
// assembly. Call both methods on the residence's owning Qt thread.
class GimbalExchange {
public:
    template <class Dispatch>
    QJsonObject issue(const Lidar::UI::Command &command, const QJsonObject &args, Dispatch dispatch)
    {
        const auto req = args.value("requestId").toString();
        const auto action = args.value("action").toString();
        static const QRegularExpression browserId("^[0-9a-f]{16}$");
        static const QStringList allowed{"mount", "moveMechanical", "moveWorld", "rotatePan", "scanPan", "scanTilt", "stop"};
        if (command.op != "gimbalCommand" || !browserId.match(req).hasMatch() || !allowed.contains(action)
            || !args.value("values").isObject())
            return error(QStringLiteral("转台命令无效"));
        const auto now = QDateTime::currentMSecsSinceEpoch();
        std::erase_if(pending_, [now](const auto &item) { return item.second.deadline <= now; });
        if (pending_.size() >= 32) return error(QStringLiteral("转台命令队列忙"));
        const auto internal = QUuid::createUuid().toString(QUuid::Id128);
        pending_.emplace(internal, Pending{req, command.reply, now + 10000});
        try {
            dispatch(QJsonObject{{"type", "gimbalCommand"}, {"requestId", internal},
                                 {"action", action}, {"values", args.value("values")}});
        } catch (...) {
            pending_.erase(internal);
            throw;
        }
        return {{"type", "accepted"}};
    }
    void finish(QJsonObject result)
    {
        if (auto it = pending_.find(result.value("requestId").toString()); it != pending_.end()) {
            auto pending = std::move(it->second);
            pending_.erase(it);
            if (pending.deadline >= QDateTime::currentMSecsSinceEpoch()) {
                result.insert("requestId", pending.browserId);
                pending.reply.send(gimbalToWire(result));
            }
        }
    }
private:
    static QJsonObject error(const QString &message) { return {{"type", "error"}, {"message", message}}; }
    struct Pending { QString browserId; Lidar::UI::ReplyToken reply; qint64 deadline; };
    std::map<QString, Pending> pending_;
};

template <class Time>
QJsonObject gimbalSample(const QString &interfaceName, Time time, double pan, double tilt, double azimuth, double elevation)
{
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
    return {{"type", "sample"}, {"interfaceName", interfaceName}, {"time", qint64(millis)},
            {"values", QJsonObject{{"pan", pan}, {"tilt", tilt}, {"azimuth", azimuth}, {"elevation", elevation}}}};
}

template <class Mounting>
QJsonObject gimbalMounting(const Mounting &m)
{
    return {{"azimuth", m.azimuth()}, {"elevation", m.elevation()}, {"roll", m.roll()}};
}

} // namespace NativeWorkbench
