#include "SerialDevice.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QTimer>
#include <iostream>
#include <memory>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 2) {
        if (args[1] == "--fixture-bad")
            std::cout << std::string(20 * 1024, 'x') << '\n' << std::flush;
        else
            std::cout << "{\"type\":\"state\",\"phase\":\"online\",\"reports\":{\"temperature\":20}}\n"
                      << std::flush;
        for (std::string line; std::getline(std::cin, line);) {
            const auto in = QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
            if (in.value("type") != QJsonValue("fixtureSet")) return 3;
            std::cout << "{\"type\":\"sample\",\"value\":" << in.value("value").toDouble() << "}\n" << std::flush;
        }
        return 0;
    }
    using NativeWorkbench::SerialDevice;
    QStringList seen;
    bool badLogged = false;
    const auto fail = [&](const char *why) { std::cerr << why << '\n'; app.exit(1); };
    const auto executable = app.applicationFilePath();
    SerialDevice broken("broken", executable, "--fixture-bad", [&](const QJsonObject &e) {
        if (e.value("device") != QJsonValue("broken")) return fail("broken device ID");
        if (e.value("type") == QJsonValue("log")) badLogged = true;
        if (e.value("phase") == QJsonValue("offline")) {
            if (!badLogged) return fail("oversized output not logged");
            app.exit(0);
        }
    });
    const QJsonObject command{{"type", "fixtureSet"}, {"value", 21.5}};
    std::unique_ptr<SerialDevice> probe;
    probe = std::make_unique<SerialDevice>(
        "temperature", executable, "--fixture-json", [&](const QJsonObject &e) {
            if (e.value("device") != QJsonValue("temperature")) return fail("device ID");
            const auto phase = e.value("phase").toString();
            if (!phase.isEmpty()) seen.append(phase);
            if (phase == "online") {
                if (e.value("reports").toObject().value("temperature").toInt() != 20)
                    return fail("state changed");
                if (probe->send({{"type", "fixtureSet"}, {"value", QString(4200, 'x')}}))
                    return fail("oversized input accepted");
                if (!probe->send(command)) return fail("valid input rejected");
            } else if (e.value("type") == QJsonValue("sample")) {
                if (e.value("value").toDouble() != 21.5) return fail("reply mismatch");
                probe->close();
                if (probe->send(command)) return fail("input accepted during close");
            } else if (phase == "offline") {
                if (seen != QStringList{"connecting", "online", "disconnecting", "offline"})
                    return fail("phase order");
                if (!broken.open()) return fail("bad fixture launch");
            }
        });
    if (probe->send(command) || !seen.isEmpty()) return 2;
    QTimer::singleShot(0, &app, [&] { if (!probe->open()) fail("fixture launch"); });
    QTimer::singleShot(8000, &app, [&] { fail("fixture timeout"); });
    return app.exec();
}
