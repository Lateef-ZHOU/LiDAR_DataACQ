#include <McztDevice.h>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QStringList>

#include <chrono>
#include <cstdio>
#include <unistd.h>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 2) {
        std::fputs("Usage: lidar-gimbal interface\n", stderr);
        return 2;
    }

    McztDevice device(nullptr);
    const auto interfaces = device.connectionParameters().value("networkInterfaceOptions").toStringList();
    const auto index = interfaces.indexOf(args[1]);
    if (index < 0) {
        std::fprintf(stderr, "Unknown network interface: %s\n", qPrintable(args[1]));
        return 2;
    }

    QSocketNotifier stop(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&stop, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
    QObject::connect(&device, &McztDevice::logMessage, &stop, [](const std::string &message) {
        std::fprintf(stderr, "%s\n", message.c_str());
    });
    QObject::connect(&device, &McztDevice::anglesReady, &stop,
        [previous = RxTime{}](RxTime at, double pan, double tilt, double, double) mutable {
            if (at >= previous && at - previous < McztConfig::angleSampleInterval) return;
            previous = at;
            const qint64 time = std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count();
            const QJsonObject values{{"pan", pan}, {"tilt", tilt}};
            const auto json = QJsonDocument(QJsonObject{{"type", "sample"}, {"time", time}, {"values", values}})
                .toJson(QJsonDocument::Compact);
            std::fwrite(json.constData(), 1, static_cast<std::size_t>(json.size()), stdout);
            std::fputc('\n', stdout);
            std::fflush(stdout);
        });
    if (!device.open(static_cast<int>(index))) return 1;
    return app.exec();
}
