#include <Tcm232Device.h>
#ifdef LIDAR_TEMPERATURE_NATIVE_HTTP
#include "NativeTemperatureUi.h"
#include <thread>
#endif

#include <QByteArray>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#ifndef LIDAR_TEMPERATURE_NATIVE_HTTP
#include <unistd.h>
#endif

namespace {
using Tcm232::Command;
using Tcm232::Module;

constexpr std::array tcCommands{
    Command::TCADJTEMP, Command::TCACTTEMP, Command::TCSW, Command::TCOE,
    Command::TCACTVOL, Command::TCACTCUR, Command::TCERRORSTATUS,
};
constexpr std::array fanCommands{Command::FANSTARTTEMP, Command::FANACTTEMP, Command::FANSPEED};
constexpr std::array identityCommands{Command::SYSMODEL, Command::SYSSN};

QString nameOf(Command command)
{
    const auto name = Tcm232::Protocol::nameOf(command);
    return QString::fromLatin1(name.data(), name.size());
}

void writeLegacyMessage(const QJsonObject &message)
{
    const auto json = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::fwrite(json.constData(), 1, static_cast<std::size_t>(json.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

template<class Log>
void applyCommand(Tcm232::Tcm232Device &device, const QJsonObject &request, Log &&log)
{
    const auto parameter = request.value("parameter").toString();
    const bool adjustment = parameter == "TCADJTEMP";
    const bool fan = parameter == "FANSTARTTEMP";
    const bool output = parameter == "TCSW";
    if (!adjustment && !fan && !output) {
        log(QStringLiteral("未知温控参数"));
        return;
    }
    if (!device.isOpen()) {
        log(QStringLiteral("请在总控连接温控"));
        return;
    }
    const auto module = fan ? Module::FAN1 : Module::TC1;
    const auto command = fan ? Command::FANSTARTTEMP : adjustment ? Command::TCADJTEMP : Command::TCSW;
    const auto action = request.value("type").toString();
    if (action == "save" && !output && !request.contains("value")) {
        if (!device.saveParameter(module, command)) log(QStringLiteral("温控未接受保存请求"));
        return;
    }
    const auto value = request.value("value");
    const auto number = value.toDouble();
    if (action != "set" || !value.isDouble() || !std::isfinite(number) ||
        (output && number != 0 && number != 1)) {
        log(QStringLiteral("温控命令或数值无效"));
        return;
    }
    if (!device.setParameter(module, command, output ? QVariant(value.toInt()) : QVariant(number)))
        log(QStringLiteral("温控未接受设置请求"));
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
#ifdef LIDAR_TEMPERATURE_NATIVE_HTTP
    bool validPort = false;
    const auto port = args.value(2).toUShort(&validPort);
    if (args.size() != 4 || args[1].isEmpty() || !validPort || port == 0) {
        std::fputs("Usage: lidar-temperature-native SERIAL_OR_--offline PORT PUBLIC_DIR\n", stderr);
        return 2;
    }
#else
    if (args.size() != 2 || args[1].isEmpty()) {
        std::fputs("Usage: lidar-temperature /dev/serial/by-path/...\n", stderr);
        return 2;
    }
#endif

    Tcm232::Tcm232Device device(nullptr);
    QTimer poll;
    poll.setInterval(1000);
    QJsonObject reports;
    QJsonObject sample;
    qint64 sampleTime = 0;
    bool retryIdentity = false;

#ifdef LIDAR_TEMPERATURE_NATIVE_HTTP
    QString phase = QStringLiteral("connecting");
    bool reportsChanged = false;
    const auto state = [&] {
        return QJsonObject{{"type", "state"}, {"phase", phase}, {"port", args[1]}, {"reports", reports}};
    };
    std::shared_ptr<NativeTemperatureUi> residence;
    try {
        residence = std::make_shared<NativeTemperatureUi>(args[3], state);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 2;
    }
    Lidar::UI::WSCore server({NativeTemperatureUi::endpoint(port, residence, app)});
    const auto publish = [&](const QJsonObject &message) { residence->publish(message); };
    const auto reportState = [&](const char *next) {
        phase = QString::fromLatin1(next);
        reportsChanged = false;
        publish(state());
    };
#else
    const auto publish = writeLegacyMessage;
    const auto reportState = [&](const char *phase) {
        publish({{"type", "state"}, {"phase", phase}, {"port", args[1]}, {"reports", reports}});
    };
#endif
    const auto log = [&](const QString &message) {
        publish({{"type", "log"}, {"message", message}});
    };
    const auto queryRound = [&] {
        for (const auto command : tcCommands) device.query(Module::TC1, command);
        for (const auto command : fanCommands) device.query(Module::FAN1, command);
    };
    QObject::connect(&poll, &QTimer::timeout, &app, [&] {
#ifdef LIDAR_TEMPERATURE_NATIVE_HTTP
        if (reportsChanged || !sample.isEmpty()) {
            QJsonObject round{{"type", "round"}};
            if (reportsChanged) round.insert("state", state());
            if (!sample.isEmpty())
                round.insert("sample", QJsonObject{{"time", sampleTime}, {"values", sample}});
            reportsChanged = false;
            sample = {};
            publish(round);
        }
#else
        if (!sample.isEmpty()) {
            publish({{"type", "sample"}, {"time", sampleTime}, {"values", sample}});
            sample = {};
        }
#endif
        if (retryIdentity) {
            retryIdentity = false;
            for (const auto command : identityCommands)
                if (!reports.contains(nameOf(command))) device.query(Module::SYSTEM, command);
        }
        queryRound();
    });
    QObject::connect(&device, &Tcm232::Tcm232Device::packetReceived, &poll,
        [&](RxTime at, const Tcm232::Packet &packet) {
            if (!poll.isActive()) return;
            if (packet.module == Module::CMD && packet.command == Command::REPLY) {
                constexpr std::array replies{"模块或参数名错误", "执行成功", "参数名错误", "命令被禁止",
                    "值超出范围", "未知错误", "语法错误", "校验错误", "保存成功"};
                const auto code = packet.value.toInt();
                if (code >= 0 && code < static_cast<int>(replies.size())) log(QString::fromUtf8(replies[code]));
                return;
            }
            const bool relevant = (packet.module == Module::SYSTEM && std::ranges::find(identityCommands, packet.command) != identityCommands.end())
                || (packet.module == Module::TC1 && std::ranges::find(tcCommands, packet.command) != tcCommands.end())
                || (packet.module == Module::FAN1 && std::ranges::find(fanCommands, packet.command) != fanCommands.end());
            if (!relevant) return;
            const auto key = nameOf(packet.command);
            const auto value = QJsonValue::fromVariant(packet.value);
            if (reports.value(key) != value) {
                reports.insert(key, value);
#ifdef LIDAR_TEMPERATURE_NATIVE_HTTP
                reportsChanged = true;
#else
                reportState("online");
#endif
            }
            switch (packet.command) {
            case Command::TCACTTEMP:
            case Command::FANACTTEMP:
            case Command::TCACTVOL:
            case Command::TCACTCUR:
                sample.insert(key, value);
                sampleTime = std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count();
                break;
            default:
                break;
            }
        }, Qt::QueuedConnection);
    QObject::connect(&device, &Tcm232::Tcm232Device::connectionChanged, &poll,
        [&](HandleCore::ResourcePhase phase) {
            if (phase == HandleCore::ResourcePhase::Acquired && device.isOpen()) {
                reports = {};
                retryIdentity = true;
                poll.start();
                reportState("online");
                for (const auto command : identityCommands) device.query(Module::SYSTEM, command);
                queryRound();
            } else if (phase == HandleCore::ResourcePhase::Released && !device.isOpen()) {
                poll.stop();
                reports = {};
                sample = {};
                reportState("offline");
            }
        });
    QObject::connect(&device, &Tcm232::Tcm232Device::logMessage, &poll,
        [&](const std::string &message) { log(QString::fromStdString(message)); });

#ifndef LIDAR_TEMPERATURE_NATIVE_HTTP
    QByteArray pending;
    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&input, &QSocketNotifier::activated, &app, [&] {
        char buffer[4096];
        const auto count = ::read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) return;
        if (count <= 0) {
            app.exit(count == 0 ? 0 : 1);
            return;
        }
        pending.append(buffer, count);
        for (auto newline = pending.indexOf('\n'); newline >= 0; newline = pending.indexOf('\n')) {
            const auto command = QJsonDocument::fromJson(pending.first(newline));
            pending.remove(0, newline + 1);
            if (command.isObject()) applyCommand(device, command.object(), log);
            else log(QStringLiteral("温控命令格式无效"));
        }
        if (pending.size() > 4096) {
            log(QStringLiteral("温控命令过长"));
            app.exit(1);
        }
    });
#endif
#ifdef LIDAR_TEMPERATURE_NATIVE_HTTP
    const bool offline = args[1] == QStringLiteral("--offline");
    reportState(offline ? "offline" : "connecting");
    if (!offline && !device.open(args[1])) return 1;
    std::jthread network([&](std::stop_token stop) {
        int exitCode = 0;
        try {
            server.run(stop);
        } catch (const std::exception &e) {
            std::fprintf(stderr, "%s\n", e.what());
            exitCode = 1;
        }
        QMetaObject::invokeMethod(&app, [exitCode] { QCoreApplication::exit(exitCode); },
                                  Qt::QueuedConnection);
    });
#else
    reportState("connecting");
    if (!device.open(args[1])) return 1;
#endif
    return app.exec();
}
