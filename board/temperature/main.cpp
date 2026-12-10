#include <Tcm232Device.h>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QTimer>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <unistd.h>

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

void publish(const QJsonObject &message)
{
    const auto json = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::fwrite(json.constData(), 1, static_cast<std::size_t>(json.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 2 || args[1].isEmpty()) {
        std::fputs("Usage: lidar-temperature /dev/serial/by-path/...\n", stderr);
        return 2;
    }

    Tcm232::Tcm232Device device(nullptr);
    QTimer poll;
    poll.setInterval(1000);
    QJsonObject reports;
    QJsonObject sample;
    qint64 sampleTime = 0;
    bool retryIdentity = false;

    const auto reportState = [&](const char *phase) {
        publish({{"type", "state"}, {"phase", phase}, {"port", args[1]}, {"reports", reports}});
    };
    const auto queryRound = [&] {
        for (const auto command : tcCommands) device.query(Module::TC1, command);
        for (const auto command : fanCommands) device.query(Module::FAN1, command);
    };
    QObject::connect(&poll, &QTimer::timeout, &app, [&] {
        if (!sample.isEmpty()) {
            publish({{"type", "sample"}, {"time", sampleTime}, {"values", sample}});
            sample = {};
        }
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
            const bool relevant = (packet.module == Module::SYSTEM && std::ranges::find(identityCommands, packet.command) != identityCommands.end())
                || (packet.module == Module::TC1 && std::ranges::find(tcCommands, packet.command) != tcCommands.end())
                || (packet.module == Module::FAN1 && std::ranges::find(fanCommands, packet.command) != fanCommands.end());
            if (!relevant) return;
            const auto key = nameOf(packet.command);
            const auto value = QJsonValue::fromVariant(packet.value);
            if (reports.value(key) != value) {
                reports.insert(key, value);
                reportState("online");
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
    QObject::connect(&device, &Tcm232::Tcm232Device::logMessage, &poll, [](const std::string &message) {
        publish({{"type", "log"}, {"message", QString::fromStdString(message)}});
    });

    // 服务关闭管道后在所属线程退出，由设备的析构链同步关闭串口。
    QSocketNotifier stop(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&stop, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
    reportState("connecting");
    if (!device.open(args[1])) return 1;
    return app.exec();
}
