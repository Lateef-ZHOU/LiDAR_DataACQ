#include "WorkbenchUi.h"
#include "WorkbenchNetwork.h"
#include "SpectrumMetadataQt.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QMetaObject>
#include <QTimer>
#include <cstdio>
#include <exception>
#include <thread>

namespace {
QByteArray read(const QString &path, qint64 max)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error("cannot read " + path.toStdString());
    auto data = file.read(max + 1);
    if (data.size() > max) throw std::runtime_error("fixture too large");
    return data;
}

std::shared_ptr<const NativeWorkbench::SpectrumPacket> load(const QString &rawPath, const QString &metaPath)
{
    const auto raw = read(rawPath, NativeWorkbench::v5Bytes);
    const auto json = QJsonDocument::fromJson(read(metaPath, 4096));
    if (!json.isObject()) throw std::runtime_error("invalid fixture metadata JSON");
    return std::make_shared<const NativeWorkbench::SpectrumPacket>(
        NativeWorkbench::encodeCdsp(std::as_bytes(std::span(raw.constData(), size_t(raw.size()))),
                                    NativeWorkbench::spectrumMetadata(json.object())));
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    try {
        if (args.size() == 5 && args[1] == "--encode") {
            const auto packet = load(args[2], args[3]);
            QFile output(args[4]);
            if (output.exists() || !output.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
                output.write(reinterpret_cast<const char *>(packet->data()), packet->size()) != qint64(packet->size()) ||
                !output.flush()) throw std::runtime_error("cannot write new CDSP file");
            return 0;
        }
        if ((args.size() != 9 && args.size() != 10 && args.size() != 13) || args[1] != "--replay")
            throw std::invalid_argument("Usage: --replay HTTP_ROOT WORKBENCH_PUBLIC NATIVE_CDL5_JS TOTAL_PORT CDL5_PORT FRAME_V5 META_JSON [REPLAY_SAVE_ROOT [GIMBAL_PORT TEMP_PORT LASER_PORT]]\n       --encode FRAME_V5 META_JSON NEW_OUTPUT");
        bool totalOk = false, cdl5Ok = false;
        const auto total = args[5].toUShort(&totalOk), cdl5 = args[6].toUShort(&cdl5Ok);
        if (!totalOk || !cdl5Ok || !total || !cdl5) throw std::invalid_argument("invalid ports");
        NativeWorkbench::DevicePorts pages;
        if (args.size() == 13) {
            bool a = false, b = false, c = false;
            pages = {args[10].toUShort(&a), args[11].toUShort(&b), args[12].toUShort(&c)};
            if (!a || !b || !c || !pages.gimbal || !pages.temperature || !pages.laser)
                throw std::invalid_argument("invalid device ports");
        }
        const auto packet = load(args[7], args[8]);
        const auto metadata = NativeWorkbench::spectrumMetadata(QJsonDocument::fromJson(read(args[8], 4096)).object());
        NativeWorkbench::Assembly *model = nullptr;
        NativeWorkbench::Assembly assembly(args[2], args[3], args[4], total, cdl5,
            [&](const QJsonObject &command) {
                const auto type = command.value("type").toString();
                const auto device = command.value("device").toString();
                if (type == "gimbalCommand") {
                    model->event({{"type", "gimbalResult"}, {"requestId", command.value("requestId")},
                                  {"ok", true}, {"message", "offline fixture"}});
                } else if (device == "cdl5" && (type == "connect" || type == "disconnect")) {
                    model->event({{"type", "device"}, {"device", device},
                                  {"phase", type == "connect" ? "online" : "offline"}});
                } else if (device == "temperature" || device == "laser") {
                    if (type == "connect" || type == "disconnect") {
                        model->event({{"type", "state"}, {"device", device},
                                      {"phase", type == "connect" ? "online" : "offline"},
                                      {"reports", QJsonObject{}}, {"widths", QJsonArray{}}});
                    } else {
                        model->event({{"type", "log"}, {"device", device}, {"message", "offline fixture: " + type}});
                    }
                } else if (type == "capture") {
                    model->event({{"type", "captureState"}, {"phase", "capturing"}});
                    model->spectrum(metadata, packet);
                    model->event({{"type", "captureState"}, {"phase", "idle"}});
                } else if (type == "stopCapture") {
                    model->event({{"type", "captureState"}, {"phase", "idle"}});
                } else if (type == "startTask" || type == "stopTask") {
                    model->event({{"type", "taskState"}, {"id", command.value("id")},
                                  {"state", QJsonObject{{"running", false},
                                                        {"phase", "offline_fixture"}}}});
                }
            }, args.value(9), false, pages, {}, [](const QString &id) {
                return QJsonArray{QJsonObject{{"id", "fixture-" + id}, {"label", "fixture " + id}}};
            });
        model = &assembly;
        QTimer storage;
        QObject::connect(&storage, &QTimer::timeout, &app, [&] { assembly.reportStorage(); });
        storage.start(1000);
        for (const auto *device : {"cdl5", "gimbal"})
            model->event({{"type", "device"}, {"device", device}, {"phase", "online"}});
        for (const auto *id : {"fixed", "cycle", "snake"})
            model->event({{"type", "taskCreated"}, {"id", id}});
        model->event({{"type", "captureState"}, {"phase", "idle"}});
        Lidar::UI::WSCore network(model->endpoints(app), NativeWorkbench::networkFromEnv(total));
        std::jthread thread([&](std::stop_token stop) {
            int result = 0;
            try { network.run(stop); }
            catch (const std::exception &error) {
                std::fprintf(stderr, "%s\n", error.what());
                result = 1;
            }
            QMetaObject::invokeMethod(&app, [result] { QCoreApplication::exit(result); }, Qt::QueuedConnection);
        });
        return app.exec();
    } catch (const std::exception &error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 2;
    }
}
