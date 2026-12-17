#include "Cdl5RawDevice.h"
#include "native/WorkbenchUi.h"
#include "native/WorkbenchNetwork.h"
#include "native/SerialDevice.h"
#include "native/PcapConnection.h"
#include <QFile>
#include <QFileInfo>
#include <sys/stat.h>
#include "native/SpectrumMetadataQt.h"
#include <QTimer>
#include <thread>
#include <CycleTask.h>
#include <FixedTask.h>
#include "native/GimbalCommand.h"
#include <SnakeTask.h>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <cmath>
#include <cstdio>
#include <limits>
#include <map>

namespace {
using Phase = HandleCore::ResourcePhase;


qint64 millis(RxTime time)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
}

class WorkbenchRuntime final : public QObject
{
public:
    WorkbenchRuntime(std::string dma, NativeWorkbench::Assembly &web)
        : dmaPath_(std::move(dma)), web_(web),
          cdl5_([this](const auto &frame) { publishFrame(frame); })
    {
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
                notify(NativeWorkbench::gimbalSample(interface_, time, pan, tilt, azimuth, elevation));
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
        web_.event(event);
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
            notify({{"type", "captureState"}, {"phase", "fault"}, {"failure", "请在设备页连接采集卡"}});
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
        try {
            const auto &frame = collector.frame();
            const auto metadata = NativeWorkbench::spectrumMetadata(info);
            auto packet = NativeWorkbench::encodeCdsp(std::as_bytes(std::span(frame)), metadata);
            web_.spectrum(metadata, std::make_shared<const NativeWorkbench::SpectrumPacket>(std::move(packet)));
        } catch (const std::exception &exception) {
            report(exception.what());
        }
    }

public:
    void command(const QJsonObject &request)
    {
        const auto type = request.value("type").toString();
        const auto id = request.value("id").toString();
        if (type == "connect" || type == "disconnect") {
            changeConnection(request.value("device").toString(), type == "connect", request.value("resource").toString());
        } else if (type == "gimbalCommand") {
            const auto message = NativeWorkbench::executeGimbalCommand(gimbal_, request.value("action").toString(), request.value("values").toObject());
            notify(NativeWorkbench::gimbalResult(request.value("requestId"), message));
        } else if (type == "capture") {
            if (!cdl5_.isOpen()) report("请在设备页连接采集卡");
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
        notify({{"type", "gimbalMounting"}, {"mounting", NativeWorkbench::gimbalMounting(mounting)}});
    }

    void changeConnection(const QString &id, bool open, const QString &resource)
    {
        const auto failed = [&](const QString &message) {
            notify({{"type", "connectionError"}, {"device", id}, {"message", message}});
        };
        if (id == "gimbal") {
            if (open && gimbalPhase_ == "offline") {
                const auto adapter = NativeWorkbench::pcapConnection(resource);
                if (!adapter) return failed(QStringLiteral("所选网卡已不可用，请刷新"));
                if (!gimbal_.openNetwork(*adapter)) return failed(QStringLiteral("转台连接请求未提交"));
                interface_ = QString::fromStdString(adapter->friendlyName);
                gimbalPhase_ = QStringLiteral("connecting");
            } else if (!open && !gimbal_.holder()) gimbal_.close();
        } else if (id == "cdl5") {
            if (open && cdl5Phase_ == "offline") {
                if (resource != QString::fromStdString(dmaPath_))
                    return failed(QStringLiteral("所选 DMA 不属于此采集卡"));
                if (!cdl5_.open(Cdl5DmaHandle::parameters(dmaPath_)))
                    return failed(QStringLiteral("采集卡连接请求未提交"));
                cdl5Phase_ = QStringLiteral("connecting");
            } else if (!open && !cdl5_.holder()) cdl5_.close();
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
    NativeWorkbench::Assembly &web_;
    std::string sessionDir_;
    QString sessionId_;
    quint64 frameSeq_ = 0;
    McztDevice gimbal_{nullptr};
    Cdl5RawDevice cdl5_;
    std::map<QString, std::unique_ptr<TaskBase>> tasks_;
};

static_assert(StationaryObject<WorkbenchRuntime>);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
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
                if (operation == "connect") {
                    const auto resource = command.value("resource").toString();
                    const auto path = QFileInfo(resource).canonicalFilePath();
                    auto *other = serial == temperature ? laser : temperature;
                    if (!resource.startsWith("/dev/") || !NativeWorkbench::SerialDevice::ports().contains(path) ||
                        (other && other->holdsPort(path))) {
                        assembly->event({{"type", "connectionError"}, {"device", device},
                                         {"message", QStringLiteral("串口不可用或已被另一设备占用，请刷新")}});
                        return;
                    }
                    accepted = serial->open(path);
                }
                else if (operation == "disconnect") serial->close();
                else {
                    auto body = command;
                    body.remove("device");
                    accepted = serial->send(body);
                }
                if (!accepted) assembly->event({{"type", operation == "connect" ? "connectionError" : "error"}, {"device", device},
                                                {"message", QStringLiteral("串口设备未接收命令")}});
            }, "/data/emmc", true, pages, {}, [&](const QString &device) {
                if (device == "gimbal") return NativeWorkbench::pcapConnections();
                QJsonArray options;
                if (device == "cdl5") {
                    struct stat dma {}, ctrl {};
                    if (::stat(QFile::encodeName(arguments[2]).constData(), &dma) == 0 && S_ISCHR(dma.st_mode) &&
                        ::stat("/dev/cdl5_ctrl", &ctrl) == 0 && S_ISCHR(ctrl.st_mode))
                        options.append(QJsonObject{{"id", arguments[2]}, {"label", arguments[2]}});
                } else {
                    const auto ports = NativeWorkbench::SerialDevice::ports();
                    const auto configured = device == "temperature" ? arguments.value(12) : arguments.value(14);
                    const auto canonical = QFileInfo(configured).canonicalFilePath();
                    if (configured.startsWith("/dev/") && ports.contains(canonical))
                        options.append(QJsonObject{{"id", configured}, {"label", configured}});
                    for (const auto &port : ports)
                        if (port != canonical)
                            options.append(QJsonObject{{"id", port}, {"label", port}});
                }
                return options;
            });
        assembly = &web;
        std::unique_ptr<NativeWorkbench::SerialDevice> temperatureOwner, laserOwner;
        if (allPages) {
            const auto onSerial = [&web](const QJsonObject &event) { web.event(event); };
            temperatureOwner = std::make_unique<NativeWorkbench::SerialDevice>("temperature", arguments[11], arguments[12], onSerial);
            laserOwner = std::make_unique<NativeWorkbench::SerialDevice>("laser", arguments[13], arguments[14], onSerial);
            temperature = temperatureOwner.get();
            laser = laserOwner.get();
        }
        WorkbenchRuntime business(arguments[2].toStdString(), web);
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
}
