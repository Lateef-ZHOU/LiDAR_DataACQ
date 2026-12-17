#include "Cdl5RawDevice.h"
#ifdef LIDAR_WORKBENCH_NATIVE_HTTP
#include "native/WorkbenchUi.h"
#include "native/WorkbenchNetwork.h"
#include "native/SerialDevice.h"
#include "native/SpectrumMetadataQt.h"
#include <QTimer>
#include <thread>
#endif
#include <CycleTask.h>
#include <FixedTask.h>
#include <McztDevice.h>
#include <SnakeTask.h>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QUuid>
#include <QtEndian>

#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <limits>
#include <map>
#include <unistd.h>

namespace {
using Phase = HandleCore::ResourcePhase;

#ifndef LIDAR_WORKBENCH_NATIVE_HTTP
void writeNotification(const QJsonObject &event)
{
    const auto bytes = QJsonDocument(event).toJson(QJsonDocument::Compact);
    std::fwrite(bytes.constData(), 1, static_cast<std::size_t>(bytes.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

bool writeFrameBytes(const void *data, std::size_t size)
{
    auto *bytes = static_cast<const char *>(data);
    while (size) {
        const auto written = ::write(3, bytes, size);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        bytes += written;
        size -= static_cast<std::size_t>(written);
    }
    return true;
}

#endif

qint64 millis(RxTime time)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
}

class WorkbenchRuntime final : public QObject
{
public:
#ifdef LIDAR_WORKBENCH_NATIVE_HTTP
    WorkbenchRuntime(QString interfaceName, std::string dma, NativeWorkbench::Assembly &web)
        : interface_(std::move(interfaceName)), dmaPath_(std::move(dma)), web_(web),
          cdl5_([this](const auto &frame) { publishFrame(frame); })
    {
#else
    WorkbenchRuntime(QString interfaceName, std::string dma)
        : interface_(std::move(interfaceName)), dmaPath_(std::move(dma)),
          cdl5_([this](const auto &frame) { publishFrame(frame); }), stdinReady_(STDIN_FILENO, QSocketNotifier::Read)
    {
        connect(&stdinReady_, &QSocketNotifier::activated, this, &WorkbenchRuntime::readCommands);
#endif
        connect(&gimbal_, &McztDevice::connectionChanged, this, [this](Phase phase) {
            gimbalPhase_ = connectionPhase(phase);
            deviceState();
        });
        connect(&cdl5_, &Cdl5RawDevice::connectionChanged, this, [this](Phase phase) {
            cdl5Phase_ = connectionPhase(phase);
            deviceState();
        });
        connect(&gimbal_, &McztDevice::lockChanged, this, [this] { deviceState(); });
        connect(&cdl5_, &Cdl5RawDevice::lockChanged, this, [this] { deviceState(); });
        connect(&gimbal_, &McztDevice::logMessage, this, [this](const std::string &message) { report(message); });
        connect(&cdl5_, &Cdl5RawDevice::logMessage, this, [this](const std::string &message) { report(message); });
        connect(&gimbal_, &McztDevice::mountingChanged, this, &WorkbenchRuntime::publishMounting);
        connect(&gimbal_, &McztDevice::anglesReady, this,
            [this, previous = RxTime{}](RxTime time, double pan, double tilt, double azimuth, double elevation) mutable {
                if (time >= previous && time - previous < McztConfig::angleSampleInterval) return;
                previous = time;
                notify({{"type", "sample"}, {"interfaceName", interface_}, {"time", millis(time)},
                        {"values", QJsonObject{{"pan", pan}, {"tilt", tilt},
                                               {"azimuth", azimuth}, {"elevation", elevation}}}});
            });
        deviceState();
        publishMounting(gimbal_.mounting());
    }

    ~WorkbenchRuntime() override
    {
        // 任务持有的协程先撤单归还锁，再关闭设备线程。
        tasks_.clear();
        cdl5_.cancelTest();
        cdl5_.close();
        gimbal_.close();
    }

private:
    static QString connectionPhase(Phase phase)
    {
        switch (phase) {
        case Phase::Acquired: return QStringLiteral("online");
        case Phase::AboutToRelease: return QStringLiteral("disconnecting");
        default: return QStringLiteral("offline");
        }
    }

    void notify(const QJsonObject &event) const
    {
#ifdef LIDAR_WORKBENCH_NATIVE_HTTP
        web_.event(event);
#else
        writeNotification(event);
#endif
    }

    void report(const std::string &message) const
    {
        notify({{"type", "log"}, {"message", QString::fromStdString(message)}});
    }

    void deviceState() const
    {
        const auto owner = [](const DeviceBase &device) -> QJsonValue {
            const auto name = device.holder();
            if (name) return QString::fromStdString(*name);
            return QJsonValue::Null;
        };
        notify({{"type", "device"}, {"device", "gimbal"}, {"phase", gimbalPhase_},
                {"holder", owner(gimbal_)}, {"interfaceName", interface_}});
        notify({{"type", "device"}, {"device", "cdl5"}, {"phase", cdl5Phase_}, {"holder", owner(cdl5_)}});
        if (!cdl5_.isOpen()) {
            notify({{"type", "captureState"}, {"phase", "fault"}, {"failure", "请在总控连接采集卡"}});
        } else if (!cdl5_.holder()) {
            notify({{"type", "captureState"}, {"phase", "idle"}});
        } else {
            notify({{"type", "captureState"}, {"phase", "capturing"}});
        }
    }

    void publishFrame(const Cdl5RawCollector &collector)
    {
        if (sessionId_.isEmpty() || sessionDir_ != collector.runtime.sessionDir) {
            sessionDir_ = collector.runtime.sessionDir;
            sessionId_ = QString::fromLatin1(QUuid::createUuid().toRfc4122().toHex());
            frameSeq_ = 0;
        }
        const auto &world = collector.runtime.pose;
        const auto pose = world ? QJsonValue(QJsonObject{{"azimuthDeg", world->azimuth()}, {"elevationDeg", world->elevation()}})
                                : QJsonValue(QJsonValue::Null);
        const QJsonObject info{{"sessionId", sessionId_}, {"frameSeq", QString::number(frameSeq_++)},
            {"frameTimeMs", millis(collector.frameTime())}, {"accumSec", collector.accumSec},
            {"pose", pose}, {"sync", collector.runtime.sync}};
#ifdef LIDAR_WORKBENCH_NATIVE_HTTP
        try {
            const auto &frame = collector.frame();
            const auto metadata = NativeWorkbench::spectrumMetadata(info);
            auto packet = NativeWorkbench::encodeCdsp(std::as_bytes(std::span(frame)), metadata);
            web_.spectrum(metadata, std::make_shared<const NativeWorkbench::SpectrumPacket>(std::move(packet)));
        } catch (const std::exception &exception) {
            report(exception.what());
        }
#else
        const auto metadata = QJsonDocument(info).toJson(QJsonDocument::Compact);
        const auto size = qToLittleEndian(static_cast<quint32>(metadata.size()));
        if (!writeFrameBytes(&size, sizeof(size)) || !writeFrameBytes(metadata.data(), metadata.size())
            || !writeFrameBytes(collector.frame().data(), collector.frame().size())) {
            report("Web 谱流管道已关闭");
            QCoreApplication::exit(1);
        }
#endif
    }

#ifndef LIDAR_WORKBENCH_NATIVE_HTTP
    void readCommands()
    {
        char buffer[4096];
        const auto count = ::read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) return;
        if (count <= 0) { QCoreApplication::exit(count == 0 ? 0 : 1); return; }
        pending_.append(buffer, count);
        for (auto newline = pending_.indexOf('\n'); newline >= 0; newline = pending_.indexOf('\n')) {
            const auto bytes = pending_.first(newline);
            pending_.remove(0, newline + 1);
            const auto document = QJsonDocument::fromJson(bytes);
            if (document.isObject()) command(document.object());
            else report("板端命令格式无效");
        }
        if (pending_.size() > 8192) { report("板端命令过长"); QCoreApplication::exit(1); }
    }

#else
public:
#endif
    void command(const QJsonObject &request)
    {
        const auto type = request.value("type").toString();
        const auto id = request.value("id").toString();
        if (type == "connect" || type == "disconnect") {
            changeConnection(request.value("device").toString(), type == "connect");
        } else if (type == "gimbalCommand") {
            const auto message = gimbalCommand(request.value("action").toString(), request.value("values").toObject());
            notify({{"type", "gimbalResult"}, {"requestId", request.value("requestId")},
                    {"ok", message.isEmpty()}, {"message", message}});
        } else if (type == "capture") {
            if (!cdl5_.isOpen()) report("请在总控连接采集卡");
            else if (cdl5_.holder()) report("采集卡已被占用");
            else cdl5_.startTest(1, false, {}, QUuid::createUuid().toString().toStdString());
        } else if (type == "stopCapture") {
            cdl5_.cancelTest();
        } else if (type == "createTask") {
            createTask(id, request.value("kind").toString());
        } else if (const auto task = tasks_.find(id); task != tasks_.end()) {
            if (type == "startTask") startTask(id, *task->second, request.value("settings").toObject());
            else if (type == "previewTask") previewTask(id, *task->second, request.value("settings").toObject());
            else if (type == "stopTask") task->second->stop();
            else if (type == "destroyTask") {
                if (task->second->running()) task->second->stop();
                tasks_.erase(task);
                notify({{"type", "taskRemoved"}, {"id", id}});
            }
        } else report("板端命令或任务不存在");
    }

private:
    void publishMounting(const WorldModel &mounting) const
    {
        notify({{"type", "gimbalMounting"}, {"mounting", QJsonObject{
            {"azimuth", mounting.azimuth()}, {"elevation", mounting.elevation()}, {"roll", mounting.roll()}}}});
    }

    QString gimbalCommand(const QString &action, const QJsonObject &values)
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
        const auto rejected = QStringLiteral("转台未接受命令，请查看总控日志");
        if (gimbal_.holder()) return QStringLiteral("转台已被任务占用");
        if (action == "mount") {
            const auto azimuth = number("azimuth"), elevation = number("elevation"), roll = number("roll");
            if (!worldAnglesValid(azimuth, elevation) || !inRange(roll, -180, 180)) return invalid;
            return gimbal_.setMounting(azimuth, elevation, roll) ? QString{} : rejected;
        }
        if (!gimbal_.isOpen()) return QStringLiteral("请在总控连接转台");
        if (action == "stop") return gimbal_.issueStop() ? QString{} : rejected;

        if (action == "moveMechanical" || action == "moveWorld") {
            const auto panSpeed = number("panSpeed"), tiltSpeed = number("tiltSpeed");
            if (!inRange(panSpeed, McztConfig::speedStep, McztVocab::PanSpeedMax) ||
                !inRange(tiltSpeed, McztConfig::speedStep, McztVocab::TiltSpeedMax)) return invalid;
            if (action == "moveWorld") {
                const auto azimuth = number("azimuth"), elevation = number("elevation");
                if (!worldAnglesValid(azimuth, elevation)) return invalid;
                const auto pose = gimbal_.gimbalOf(WorldModel(azimuth, elevation));
                return gimbal_.issueGoTo(pose.pan(), pose.tilt(), panSpeed, tiltSpeed) ? QString{} : rejected;
            }
            const auto pan = number("pan"), tilt = number("tilt");
            if (!inRange(pan, McztVocab::PanAngleMin, McztVocab::PanAngleMax) ||
                !inRange(tilt, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax)) return invalid;
            return gimbal_.issueGoTo(pan, tilt, panSpeed, tiltSpeed) ? QString{} : rejected;
        }

        const auto speed = number("speed");
        if (action == "rotatePan") {
            if (!inRange(speed, McztConfig::speedStep, McztVocab::PanSpeedMax)) return invalid;
            return gimbal_.rotatePan(speed) ? QString{} : rejected;
        }
        const auto from = number("from"), to = number("to");
        if (action == "scanPan") {
            if (!inRange(from, McztVocab::PanAngleMin, McztVocab::PanAngleMax) ||
                !inRange(to, McztVocab::PanAngleMin, McztVocab::PanAngleMax) ||
                !inRange(speed, McztConfig::speedStep, McztVocab::PanSpeedMax)) return invalid;
            return gimbal_.scanPan(from, to, speed) ? QString{} : rejected;
        }
        if (action == "scanTilt") {
            if (!inRange(from, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax) ||
                !inRange(to, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax) || from > to ||
                !inRange(speed, McztConfig::speedStep, McztVocab::TiltSpeedMax)) return invalid;
            return gimbal_.scanTilt(from, to, speed) ? QString{} : rejected;
        }
        return QStringLiteral("无法识别转台命令");
    }

    void changeConnection(const QString &id, bool open)
    {
        if (id == "gimbal") {
            if (open && gimbalPhase_ == "offline") {
                const auto names = gimbal_.connectionParameters().value("networkInterfaceOptions").toStringList();
                const auto index = names.indexOf(interface_);
                if (index >= 0 && gimbal_.open(static_cast<int>(index))) gimbalPhase_ = QStringLiteral("connecting");
                else report("转台连接请求未提交");
            } else if (!open) gimbal_.close();
        } else if (id == "cdl5") {
            if (open && cdl5Phase_ == "offline") {
                if (cdl5_.open(Cdl5DmaHandle::parameters(dmaPath_))) cdl5Phase_ = QStringLiteral("connecting");
                else report("采集卡连接请求未提交");
            } else if (!open) cdl5_.close();
        }
        deviceState();
    }

    void createTask(const QString &id, const QString &kind)
    {
        std::unique_ptr<TaskBase> task;
        if (kind == "fixed") task = std::make_unique<FixedTask>(nullptr);
        if (kind == "cycle") task = std::make_unique<CycleTask>(nullptr);
        if (kind == "snake") task = std::make_unique<SnakeTask>(nullptr);
        if (!task || id.isEmpty() || tasks_.contains(id) || !task->addGimbal(&gimbal_) || !task->addCard(&cdl5_)) {
            notify({{"type", "taskCreateFailed"}, {"id", id}, {"message", "任务创建失败"}});
            return;
        }
        connect(task.get(), &TaskBase::logMessage, this, [this, id](const std::string &message) {
            notify({{"type", "taskLog"}, {"id", id}, {"message", QString::fromStdString(message)}});
        });
        connect(task.get(), &TaskBase::runChanged, this, [this, id](const TaskRunState &state) {
            notify({{"type", "taskState"}, {"id", id}, {"state", QJsonObject{
                {"phase", state.phaseText()}, {"running", state.running()}, {"beam", state.beamText()},
                {"delivered", state.deliveredText()}, {"scope", state.scopeText}}}});
        });
        tasks_.emplace(id, std::move(task));
        notify({{"type", "taskCreated"}, {"id", id}});
    }

    void startTask(const QString &id, TaskBase &task, const QJsonObject &settings)
    {
        if (!gimbal_.isOpen() || !cdl5_.isOpen()) {
            notify({{"type", "taskLog"}, {"id", id}, {"message", "请先在总控连接转台和采集卡"}});
            return;
        }
        constexpr auto invalid = std::numeric_limits<double>::quiet_NaN();
        QList<double> azimuths;
        for (const auto &angle : settings.value("azimuths").toArray()) azimuths.append(angle.toDouble(invalid));
        task.start(&gimbal_, {&cdl5_}, std::move(azimuths), settings.value("elevation").toDouble(invalid),
            settings.value("accumSec").toInt(-1), settings.value("settleSec").toInt(-1), false, {},
            settings.value("panSpeed").toDouble(invalid), settings.value("tiltSpeed").toDouble(invalid));
    }

    void previewTask(const QString &id, const TaskBase &task, const QJsonObject &settings) const
    {
        constexpr auto invalid = std::numeric_limits<double>::quiet_NaN();
        const auto azimuths = settings.value("azimuths").toArray();
        const double elevation = settings.value("elevation").toDouble(invalid);
        const double panSpeed = settings.value("panSpeed").toDouble(invalid);
        const double tiltSpeed = settings.value("tiltSpeed").toDouble(invalid);
        const int settle = settings.value("settleSec").toInt(-1);
        QJsonArray preview;
        if (azimuths.size() == task.beamCount() && std::isfinite(elevation)) {
            for (const auto &entry : azimuths) {
                const double azimuth = entry.toDouble(invalid);
                if (!std::isfinite(azimuth)) { preview = {}; break; }
                const auto pose = gimbal_.gimbalOf(WorldModel(azimuth, elevation));
                const bool valid = bool(gimbal_.paramsFor(pose, std::chrono::seconds(settle), panSpeed, tiltSpeed));
                preview.append(QJsonObject{{"pan", pose.pan()}, {"tilt", pose.tilt()}, {"valid", valid}});
            }
        }
        notify({{"type", "taskState"}, {"id", id}, {"state", QJsonObject{{"preview", preview}}}});
        if (preview.isEmpty()) notify({{"type", "taskLog"}, {"id", id}, {"message", "波束参数无效"}});
    }

    QString interface_;
    std::string dmaPath_;
    QString gimbalPhase_ = QStringLiteral("offline");
    QString cdl5Phase_ = QStringLiteral("offline");
#ifdef LIDAR_WORKBENCH_NATIVE_HTTP
    NativeWorkbench::Assembly &web_;
#else
    QByteArray pending_;
#endif
    std::string sessionDir_;
    QString sessionId_;
    quint64 frameSeq_ = 0;
    McztDevice gimbal_{nullptr};
    Cdl5RawDevice cdl5_;
#ifndef LIDAR_WORKBENCH_NATIVE_HTTP
    QSocketNotifier stdinReady_;
#endif
    std::map<QString, std::unique_ptr<TaskBase>> tasks_;
};

static_assert(StationaryObject<WorkbenchRuntime>);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
#ifdef LIDAR_WORKBENCH_NATIVE_HTTP
    bool totalOk = false, spectrumOk = false;
    const auto total = arguments.value(6).toUShort(&totalOk);
    const auto spectrum = arguments.value(7).toUShort(&spectrumOk);
    NativeWorkbench::DevicePorts pages;
    bool gimbalOk = true, temperatureOk = true, laserOk = true;
    const bool allPages = arguments.size() == 15;
    if (allPages) {
        pages.gimbal = arguments[8].toUShort(&gimbalOk);
        pages.temperature = arguments[9].toUShort(&temperatureOk);
        pages.laser = arguments[10].toUShort(&laserOk);
        gimbalOk = gimbalOk && pages.gimbal != 0;
        temperatureOk = temperatureOk && pages.temperature != 0;
        laserOk = laserOk && pages.laser != 0;
    }
    if ((!allPages && arguments.size() != 8) || !totalOk || !spectrumOk || !total || !spectrum ||
        total == spectrum || !gimbalOk || !temperatureOk || !laserOk) {
        std::fputs("Usage: lidar-workbench-native interface dma-device HTTP_ROOT PUBLIC_DIR NATIVE_CDL5_JS TOTAL_PORT CDL5_PORT [GIMBAL_PORT TEMP_PORT LASER_PORT TEMP_BIN TEMP_SERIAL LASER_BIN LASER_SERIAL]\n", stderr);
        return 2;
    }
    try {
        WorkbenchRuntime *runtime = nullptr;
        NativeWorkbench::SerialDevice *temperature = nullptr;
        NativeWorkbench::SerialDevice *laser = nullptr;
        NativeWorkbench::Assembly *assembly = nullptr;
        NativeWorkbench::Assembly web(arguments[3], arguments[4], arguments[5], total, spectrum,
            [&](const QJsonObject &command) {
                const auto device = command.value("device").toString();
                const auto operation = command.value("type").toString();
                auto *serial = device == "temperature" ? temperature : device == "laser" ? laser : nullptr;
                if (!serial) {
                    runtime->command(command);
                    return;
                }
                bool accepted = true;
                if (operation == "connect") accepted = serial->open();
                else if (operation == "disconnect") serial->close();
                else {
                    auto body = command;
                    body.remove("device");
                    accepted = serial->send(body);
                }
                if (!accepted) assembly->event({{"type", "error"}, {"device", device},
                                                {"message", QStringLiteral("串口设备未接收命令")}});
            }, "/data/emmc", true, pages);
        assembly = &web;
        std::unique_ptr<NativeWorkbench::SerialDevice> temperatureOwner, laserOwner;
        if (allPages) {
            const auto onSerial = [&web](const QJsonObject &event) { web.event(event); };
            temperatureOwner = std::make_unique<NativeWorkbench::SerialDevice>("temperature", arguments[11], arguments[12], onSerial);
            laserOwner = std::make_unique<NativeWorkbench::SerialDevice>("laser", arguments[13], arguments[14], onSerial);
            temperature = temperatureOwner.get();
            laser = laserOwner.get();
        }
        WorkbenchRuntime business(arguments[1], arguments[2].toStdString(), web);
        runtime = &business;
        for (const auto *id : {"fixed", "cycle", "snake"})
            business.command({{"type", "createTask"}, {"id", id}, {"kind", id}});
        QTimer storage;
        QObject::connect(&storage, &QTimer::timeout, &app, [&] { web.reportStorage(); });
        storage.start(1000);
        Lidar::UI::WSCore server(web.endpoints(app), NativeWorkbench::networkFromEnv(total));
        std::jthread network([&](std::stop_token stop) {
            int result = 0;
            try { server.run(stop); }
            catch (const std::exception &e) { std::fprintf(stderr, "%s\n", e.what()); result = 1; }
            QMetaObject::invokeMethod(&app, [result] { QCoreApplication::exit(result); }, Qt::QueuedConnection);
        });
        return app.exec();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
#else
    if (arguments.size() != 3) {
        std::fputs("Usage: lidar-workbench interface dma-device\n", stderr);
        return 2;
    }
    std::signal(SIGPIPE, SIG_IGN);
    const WorkbenchRuntime runtime(arguments[1], arguments[2].toStdString());
    return app.exec();
#endif
}
