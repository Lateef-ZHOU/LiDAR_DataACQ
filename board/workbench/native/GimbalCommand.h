#pragma once

#include <McztDevice.h>
#include <QJsonObject>
#include <limits>

namespace NativeWorkbench {

template <class Device>
QString executeGimbalCommand(Device &device, const QString &action, const QJsonObject &values)
{
    const auto number = [&values](const char *name) {
        return values.value(QLatin1StringView(name)).toDouble(std::numeric_limits<double>::quiet_NaN());
    };
    const auto inRange = [](double value, double minimum, double maximum) {
        return minimum <= value && value <= maximum;
    };
    const auto worldAnglesValid = [&](double azimuth, double elevation) {
        return inRange(azimuth, 0, 360) && inRange(elevation, -180, 180);
    };
    const auto invalid = QStringLiteral("转台参数超出范围或不是有效数字");
    const auto rejected = QStringLiteral("转台未接受命令，请检查连接");
    if (device.holder()) return QStringLiteral("转台已被任务占用");
    if (action == "mount") {
        const auto azimuth = number("azimuth"), elevation = number("elevation"), roll = number("roll");
        if (!worldAnglesValid(azimuth, elevation) || !inRange(roll, -180, 180)) return invalid;
        return device.setMounting(azimuth, elevation, roll) ? QString{} : rejected;
    }
    if (!device.isOpen()) return QStringLiteral("转台未连接");
    if (action == "stop") return device.issueStop() ? QString{} : rejected;

    if (action == "moveMechanical" || action == "moveWorld") {
        const auto panSpeed = number("panSpeed"), tiltSpeed = number("tiltSpeed");
        if (!inRange(panSpeed, McztConfig::speedStep, McztVocab::PanSpeedMax) ||
            !inRange(tiltSpeed, McztConfig::speedStep, McztVocab::TiltSpeedMax)) return invalid;
        if (action == "moveWorld") {
            const auto azimuth = number("azimuth"), elevation = number("elevation");
            if (!worldAnglesValid(azimuth, elevation)) return invalid;
            const auto pose = device.gimbalOf(WorldModel(azimuth, elevation));
            return device.issueGoTo(pose.pan(), pose.tilt(), panSpeed, tiltSpeed) ? QString{} : rejected;
        }
        const auto pan = number("pan"), tilt = number("tilt");
        if (!inRange(pan, McztVocab::PanAngleMin, McztVocab::PanAngleMax) ||
            !inRange(tilt, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax)) return invalid;
        return device.issueGoTo(pan, tilt, panSpeed, tiltSpeed) ? QString{} : rejected;
    }

    const auto speed = number("speed");
    if (action == "rotatePan") {
        if (!inRange(speed, McztConfig::speedStep, McztVocab::PanSpeedMax)) return invalid;
        return device.rotatePan(speed) ? QString{} : rejected;
    }
    const auto from = number("from"), to = number("to");
    if (action == "scanPan") {
        if (!inRange(from, McztVocab::PanAngleMin, McztVocab::PanAngleMax) ||
            !inRange(to, McztVocab::PanAngleMin, McztVocab::PanAngleMax) ||
            !inRange(speed, McztConfig::speedStep, McztVocab::PanSpeedMax)) return invalid;
        return device.scanPan(from, to, speed) ? QString{} : rejected;
    }
    if (action == "scanTilt") {
        if (!inRange(from, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax) ||
            !inRange(to, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax) || from > to ||
            !inRange(speed, McztConfig::speedStep, McztVocab::TiltSpeedMax)) return invalid;
        return device.scanTilt(from, to, speed) ? QString{} : rejected;
    }
    return QStringLiteral("无法识别转台命令");
}

} // namespace NativeWorkbench
