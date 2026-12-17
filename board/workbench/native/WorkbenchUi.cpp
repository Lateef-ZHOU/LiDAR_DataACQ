#include "WorkbenchUi.h"

#include <json/reader.h>
#include <json/writer.h>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMetaObject>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace NativeWorkbench {
namespace {
using Lidar::UI::Asset;
using Lidar::UI::Assets;
using Lidar::UI::Command;

QJsonObject error(const QString &message) { return {{"type", "error"}, {"message", message}}; }
QJsonObject accepted() { return {{"type", "accepted"}}; }

QJsonObject arguments(const Command &command)
{
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    return QJsonDocument::fromJson(QByteArray::fromStdString(Json::writeString(writer, command.args))).object();
}

Json::Value toWire(const QJsonObject &object)
{
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    Json::CharReaderBuilder builder;
    std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    Json::Value value;
    if (!reader->parse(bytes.constData(), bytes.constData()+bytes.size(), &value, nullptr))
        throw std::logic_error("cannot encode workbench JSON");
    return value;
}

std::string read(const QDir &dir, const QString &file)
{
    QFile input(dir.filePath(file));
    if (!input.open(QIODevice::ReadOnly))
        throw std::runtime_error(("missing UI asset: " + input.fileName()).toStdString());
    return input.readAll().toStdString();
}

std::string markHtml(std::string html)
{
    const auto pos = html.find("<html");
    if (pos == std::string::npos) throw std::runtime_error("missing HTML root");
    html.insert(pos + 5, " data-native-ui=\"1\"");
    const auto head = html.find("</head>");
    if (head == std::string::npos) throw std::runtime_error("missing HTML head");
    html.insert(head, "<link rel=\"icon\" href=\"/favicon.ico?v=qml-332\" sizes=\"any\">\n");
    return html;
}

void asset(Assets &assets, std::string route, const QDir &directory,
           const QString &file, const char *type, bool html = false)
{
    auto bytes = read(directory, file);
    if (html) bytes = markHtml(std::move(bytes));
    assets.emplace(std::move(route), Asset{type, std::move(bytes)});
}

constexpr char text[] = "text/html; charset=utf-8";
constexpr char css[] = "text/css; charset=utf-8";
constexpr char js[] = "text/javascript; charset=utf-8";

Assets totalAssets(const QDir &http, const QDir &sibling, const QDir &native)
{
    Assets assets;
    asset(assets, "/", sibling, "index.html", text, true);
    asset(assets, "/favicon.ico", sibling, "favicon.ico", "image/x-icon");
    asset(assets, "/workbench.js", native, "workbench-main.js", js);
    asset(assets, "/style.css", http, "ui/workbench.css", css);
    asset(assets, "/ui/theme.css", http, "ui/theme.css", css);
    asset(assets, "/task.css", http, "task-ui/task.css", css);
    asset(assets, "/task-settings.js", http, "task-ui/task-settings.js", js);
    asset(assets, "/task.js", native, "task-main.js", js);
    asset(assets, "/combo-box.js", native, "combo-box.js", js);
    const auto form = read(http, "task-ui/form.html");
    for (const auto *id : {"fixed", "cycle", "snake"}) {
        auto page = markHtml(read(http, QString::fromLatin1(id) + "/index.html"));
        const std::string placeholder = "<!-- TASK_UI -->";
        const auto position = page.find(placeholder);
        if (position == std::string::npos) throw std::runtime_error("task page missing form entry");
        page.replace(position, placeholder.size(), form);
        assets.emplace("/task/" + std::string(id), Asset{text, std::move(page)});
    }
    return assets;
}

Assets cdl5Assets(const QDir &http, const QString &nativeJs, const QDir &publicAssets)
{
    Assets assets;
    asset(assets, "/", http, "cdl5/index.html", text, true);
    asset(assets, "/favicon.ico", publicAssets, "favicon.ico", "image/x-icon");
    asset(assets, "/style.css", http, "ui/device.css", css);
    asset(assets, "/ui/theme.css", http, "ui/theme.css", css);
    asset(assets, "/app.css", http, "cdl5/app.css", css);
    asset(assets, "/spectrum-frame.mjs", http, "cdl5/spectrum-frame.mjs", js);
    asset(assets, "/worker.mjs", http, "cdl5/worker.mjs", js);
    asset(assets, "/local-files.mjs", http, "cdl5/local-files.mjs", js);
    asset(assets, "/local-save.mjs", http, "cdl5/local-save.mjs", js);
    asset(assets, "/client-zip.js", http, "cdl5/client-zip.js", js);
    asset(assets, "/build/cdl5.mjs", http, "cdl5/wasm/cdl5.mjs", js);
    asset(assets, "/build/cdl5.wasm", http, "cdl5/wasm/cdl5.wasm", "application/wasm");
    const QFileInfo source(nativeJs);
    asset(assets, "/main.js", source.dir(), source.fileName(), js);
    asset(assets, "/device-connection.js", source.dir(), "device-connection.js", js);
    asset(assets, "/device-connection.css", source.dir(), "device-connection.css", css);
    asset(assets, "/combo-box.js", source.dir(), "combo-box.js", js);
    for (const auto *name : {"radial-profile.js", "spectrum.js", "time-plot.js", "wind-barbs.js", "wind-mesh.js",
                             "vendor/echarts.common.min.js", "vendor/three.module.js", "vendor/three.core.js",
                             "vendor/OrbitControls.js"})
        asset(assets, "/" + std::string(name), http, "charts/" + QString::fromLatin1(name), js);
    return assets;
}

Assets auxiliaryAssets(const QDir &http, const QDir &native, const QString &id, const QDir &publicAssets)
{
    Assets assets;
    const auto prefix = id + "/";
    asset(assets, "/", http, prefix + "index.html", text, true);
    asset(assets, "/favicon.ico", publicAssets, "favicon.ico", "image/x-icon");
    asset(assets, "/style.css", http, "ui/device.css", css);
    asset(assets, "/ui/theme.css", http, "ui/theme.css", css);
    asset(assets, "/trend.css", http, "charts/trend.css", css);
    asset(assets, "/trend.js", http, "charts/trend.js", js);
    asset(assets, "/vendor/echarts.common.min.js", http, "charts/vendor/echarts.common.min.js", js);
    const auto script = id == "temperature" ? "/app.js" : "/" + id.toStdString() + ".js";
    asset(assets, script, native, id + "-main.js", js);
    asset(assets, "/device-connection.js", native, "device-connection.js", js);
    asset(assets, "/device-connection.css", native, "device-connection.css", css);
    asset(assets, "/combo-box.js", native, "combo-box.js", js);
    asset(assets, "/" + id.toStdString() + ".css", http, prefix + id + ".css", css);
    return assets;
}

bool numberIn(const QJsonObject &args, const char *key, double lo, double hi, bool integer = false)
{
    const auto field = args.value(QLatin1StringView(key));
    if (!field.isDouble()) return false;
    const double value = field.toDouble();
    return std::isfinite(value) && value >= lo && value <= hi && (!integer || value == std::floor(value));
}

QJsonObject merged(QJsonObject old, const QJsonObject &changes)
{
    for (auto it = changes.constBegin(); it != changes.constEnd(); ++it) old.insert(it.key(), it.value());
    return old;
}

QJsonArray appendLog(QJsonArray logs, const QJsonValue &message)
{
    if (!message.isString() || message.toString().isEmpty()) return logs;
    if (logs.size() >= 50) logs.removeFirst();
    logs.append(QJsonObject{{"time", QDateTime::currentMSecsSinceEpoch()}, {"message", message}});
    return logs;
}

bool validSettings(const QString &id, const QJsonObject &settings)
{
    const auto azimuths = settings.value("azimuths").toArray();
    if (azimuths.size() != (id == "fixed" ? 1 : 4)) return false;
    const auto finite = [](const QJsonValue &v) { return v.isDouble() && std::isfinite(v.toDouble()); };
    for (const auto &azimuth : azimuths) if (!finite(azimuth)) return false;
    for (const auto *field : {"elevation", "accumSec", "settleSec", "panSpeed", "tiltSpeed"})
        if (!finite(settings.value(QLatin1StringView(field)))) return false;
    const auto accum = settings.value("accumSec").toInt(-1);
    const auto settle = settings.value("settleSec").toInt(-1);
    return accum >= 1 && settle >= 2 && settings.value("panSpeed").toDouble() >= 0.1
        && settings.value("tiltSpeed").toDouble() >= 0.1;
}
} // namespace

Endpoint::Endpoint(Assets assets, Receive receive) : UICoreBase(std::move(assets)), receive_(std::move(receive)) {}
void Endpoint::onCommand(Command command) { send(toWire(receive_(command)), command.reply); }
void Endpoint::event(const QJsonObject &message) const { send(toWire(message)); }
void Endpoint::spectrum(std::shared_ptr<const SpectrumPacket> packet) const { send(std::move(packet)); }

Assembly::Assembly(QString installedHttp, QString workbenchPublic, QString nativeCdl5Js,
                   std::uint16_t totalPort, std::uint16_t cdl5Port, Business business,
                   QString spectrumRoot, bool requireEmmc, DevicePorts pages, QStringList unavailable, Enumerate enumerate)
    : business_(std::move(business)), enumerate_(std::move(enumerate)), unavailable_(std::move(unavailable)), storage_(std::move(spectrumRoot), requireEmmc),
      totalPort_(totalPort), cdl5Port_(cdl5Port),
      total_(std::make_shared<Endpoint>(totalAssets(QDir(installedHttp), QDir(workbenchPublic), QFileInfo(nativeCdl5Js).dir()),
                                        [this](const Command &c){ return totalCommand(c); })),
      cdl5_(std::make_shared<Endpoint>(cdl5Assets(QDir(installedHttp), nativeCdl5Js, QDir(workbenchPublic)),
                                       [this](const Command &c){ return cdl5Command(c); }))
{
    devices_.emplace("cdl5", QJsonObject{{"id", "cdl5"}, {"name", QStringLiteral("实测 CDL5")},
                                        {"port", cdl5Port_}, {"path", "/"}, {"phase", "offline"}});
    devices_.emplace("gimbal", QJsonObject{{"id", "gimbal"}, {"name", QStringLiteral("铭辰转台")},
                                          {"phase", "offline"}});
    const auto addPage = [&](const QString &id, const QString &name, std::uint16_t port) {
        if (!port) return;
        addDevicePage(id, name, port, auxiliaryAssets(QDir(installedHttp), QFileInfo(nativeCdl5Js).dir(), id, QDir(workbenchPublic)));
    };
    addPage("gimbal", QStringLiteral("铭辰转台"), pages.gimbal);
    addPage("temperature", QStringLiteral("业贤温控"), pages.temperature);
    addPage("laser", QStringLiteral("激光器"), pages.laser);
    for (const auto &[id, title] : std::map<QString, QString>{{"fixed", QStringLiteral("定点采集")},
             {"cycle", QStringLiteral("循环扫描")}, {"snake", QStringLiteral("蛇形扫描")}})
        tasks_.emplace(id, QJsonObject{{"id", id}, {"kind", id}, {"name", title}, {"path", "/task/" + id},
                                      {"phase", QStringLiteral("初始化")}, {"running", false}, {"ready", false},
                                      {"logs", QJsonArray{}}});
}

Assembly::Assembly(Assets gimbalAssets, std::uint16_t port, Business business, Enumerate enumerate)
    : business_(std::move(business)), enumerate_(std::move(enumerate)), storage_({}, false),
      totalPort_(0), cdl5Port_(0)
{
    addDevicePage("gimbal", QStringLiteral("铭辰转台"), port, std::move(gimbalAssets));
}

void Assembly::addDevicePage(QString id, QString name, std::uint16_t port, Assets assets)
{
    devices_[id] = QJsonObject{{"id", id}, {"name", name}, {"port", port}, {"path", "/"}, {"phase", "offline"}};
    pages_.emplace(id, DevicePage{port, std::make_shared<Endpoint>(
        std::move(assets), [this, id](const Command &c){ return auxiliaryCommand(id, c); }),
        {{"type", "state"}, {"phase", "offline"}, {"reports", QJsonObject{}}, {"widths", QJsonArray{}}}});
}

std::vector<Lidar::UI::UiEndpoint> Assembly::endpoints(QObject &owner) const
{
    const auto dispatch = [&owner](std::function<void()> work) {
        return QMetaObject::invokeMethod(&owner, std::move(work), Qt::QueuedConnection);
    };
    std::vector<Lidar::UI::UiEndpoint> configured;
    if (total_) configured.push_back({totalPort_, total_, dispatch, false});
    if (cdl5_) configured.push_back({cdl5Port_, cdl5_, dispatch, true});
    for (const auto &[id, page] : pages_) configured.push_back({page.port, page.endpoint, dispatch, false});
    return configured;
}

QString Assembly::busyReason() const
{
    for (const auto *id : {"gimbal", "cdl5"})
        if (devices_.at(id).value("phase") != QJsonValue("online")) return QStringLiteral("请先连接转台和采集卡");
    for (const auto *id : {"gimbal", "cdl5"})
        if (!devices_.at(id).value("holder").toString().isEmpty()) return QStringLiteral("设备正在使用");
    return {};
}

QJsonObject Assembly::state() const
{
    QJsonArray devices;
    QJsonArray tasks;
    for (const auto &[id, device] : devices_) devices.append(device);
    for (const auto &[id, task] : tasks_) {
        auto summary = task;
        summary.remove("logs");
        summary.remove("preview");
        if (task.value("ready").toBool() && !task.value("running").toBool())
            summary.insert("blocked", busyReason());
        tasks.append(summary);
    }
    return {{"type", "snapshot"}, {"devices", devices}, {"tasks", tasks}, {"logs", logs_}};
}

QJsonObject Assembly::taskState(const QString &id) const
{
    if (!tasks_.contains(id)) return error(QStringLiteral("任务不存在"));
    QJsonArray devices;
    for (const auto &[key, device] : devices_) {
        if (key != "cdl5" && key != "gimbal") continue;
        auto binding = device;
        binding.insert("role", key == "cdl5" ? "acquisition" : "gimbal");
        devices.append(binding);
    }
    return {{"type", "state"}, {"task", tasks_.at(id)}, {"devices", devices}};
}

QJsonObject Assembly::totalCommand(const Command &command)
{
    const auto args = arguments(command);
    const auto op = QString::fromStdString(command.op);
    if (op == "getState") return state();
    const auto id = args.value("id").toString();
    if (op == "getTask") return taskState(id);
    if (op != "startTask" && op != "previewTask" && op != "stopTask")
        return error(QStringLiteral("无法识别总控命令"));
    if (!tasks_.contains(id) || !tasks_.at(id).value("ready").toBool())
        return error(QStringLiteral("任务未就绪"));
    if (op == "stopTask") {
        business_({{"type", op}, {"id", id}});
        return accepted();
    }
    if (tasks_.at(id).value("running").toBool()) return error(QStringLiteral("任务正在运行"));
    const auto settings = args.value("settings").toObject();
    if (!validSettings(id, settings)) return error(QStringLiteral("采集参数无效"));
    if (args.contains("binding")) {
        const auto binding = args.value("binding").toObject();
        const auto cards = binding.value("cards").toArray();
        if (binding.value("gimbal") != QJsonValue("gimbal") ||
            (op == "startTask" && cards != QJsonArray{"cdl5"}))
            return error(QStringLiteral("检查转台与采集卡绑定"));
    }
    if (op == "startTask") if (const auto blocked = busyReason(); !blocked.isEmpty()) return error(blocked);
    business_({{"type", op}, {"id", id}, {"settings", settings}});
    return accepted();
}

QJsonObject Assembly::connectionCommand(const QString &id, const QString &op, const QJsonObject &args)
{
    if (unavailable_.contains(id) || (id != "cdl5" && !enumerate_))
        return error(QStringLiteral("此装配未提供该设备后端"));
    if (op == "enumerateConnections")
        return {{"type", "connectionOptions"}, {"options", enumerate_(id)}};
    const auto &device = devices_.at(id);
    const auto phase = device.value("phase").toString();
    if (op == "connect") {
        const auto resource = args.value("resource").toString();
        if (id == "cdl5" && args.contains("resource"))
            return error(QStringLiteral("CDL5 使用固定连接，无需指定设备"));
        if (id != "cdl5" && (resource.trimmed().isEmpty() || resource.size() > 512 || resource.contains(QChar::Null)))
            return error(QStringLiteral("请选择连接资源"));
        if (phase != "offline") return error(QStringLiteral("请先断开当前连接"));
        QJsonObject request{{"type", op}, {"device", id}};
        if (id != "cdl5") request.insert("resource", resource);
        business_(request);
    } else {
        if (!device.value("holder").toString().isEmpty()) return error(QStringLiteral("设备正在使用，请先停止任务或采集"));
        if (phase != "online" && phase != "connecting") return error(QStringLiteral("设备没有可断开的连接"));
        business_({{"type", op}, {"device", id}});
    }
    return accepted();
}

QJsonObject Assembly::cdl5Command(const Command &command)
{
    if (command.op == "getState") return capture_;
    const auto op = QString::fromStdString(command.op);
    if (op == "enumerateConnections") return error(QStringLiteral("CDL5 使用固定连接，无需枚举"));
    if (op == "connect" || op == "disconnect") return connectionCommand("cdl5", op, arguments(command));
    if (unavailable_.contains("cdl5")) return error(QStringLiteral("此装配未提供 CDL5 后端"));
    if (command.op == "storageStatus" || command.op == "listDirectories" || command.op == "saveDirectory"
        || command.op == "startSaving" || command.op == "stopSaving")
        return storage_.command(command.op, arguments(command));
    const auto &card = devices_.at("cdl5");
    if (command.op == "start") {
        if (card.value("phase") != QJsonValue("online") || !card.value("holder").toString().isEmpty())
            return error(QStringLiteral("采集卡未连接或已被占用"));
        manualCapture_ = true;
        business_({{"type", "capture"}});
    } else if (command.op == "stop") {
        // Only the CDL5 test owns that cancellation path; never stop a task here.
        if (!card.value("holder").toString().isEmpty() && !manualCapture_)
            return error(QStringLiteral("请从任务页停止任务"));
        business_({{"type", "stopCapture"}});
    } else return error(QStringLiteral("该功能尚未迁移到原生入口"));
    return accepted();
}

QJsonObject Assembly::gimbalControl() const
{
    return gimbalState(devices_.at("gimbal"), mounting_);
}

QJsonObject Assembly::auxiliaryCommand(const QString &id, const Command &command)
{
    const auto op = QString::fromStdString(command.op);
    const auto args = arguments(command);
    if (op == "enumerateConnections" || op == "connect" || op == "disconnect")
        return connectionCommand(id, op, args);
    if (id == "gimbal") {
        if (op == "getState") return gimbalControl();
        return gimbalExchange_.issue(command, args, business_);
    }
    auto &page = pages_.at(id);
    if (op == "getState")
        return {{"type", "snapshot"}, {"state", page.state}, {"samples", QJsonArray{}}, {"lastLog", ""}};
    if (unavailable_.contains(id)) return error(QStringLiteral("此装配未提供该设备后端"));
    if (page.state.value("phase") != QJsonValue("online")) return error(QStringLiteral("请先连接设备"));
    QJsonObject payload{{"type", op}, {"device", id}};
    if (id == "temperature") {
        const auto parameter = args.value("parameter").toString();
        const bool temperature = parameter == "TCADJTEMP" || parameter == "FANSTARTTEMP";
        const auto value = args.value("value");
        if (op == "save" && temperature && value.isUndefined()) {
            // Persist the supplied parameter only, without an invented value.
        } else if (op == "set" && ((temperature && value.isDouble() && std::isfinite(value.toDouble()))
                                  || (parameter == "TCSW" && numberIn(args, "value", 0, 1, true)))) {
            payload.insert("value", value);
        } else return error(QStringLiteral("温控参数值无效"));
        payload.insert("parameter", parameter);
    } else if (op == "mode" && args.value("internal").isBool()) {
        payload.insert("internal", args.value("internal"));
    } else if (op == "emit" && numberIn(args, "widthIndex", 0, 5, true) &&
               numberIn(args, "frequencyKhz", 5, 10, true) && numberIn(args, "powerPercent", 0, 100, true)) {
        const auto frequency = args.value("frequencyKhz").toInt();
        if (frequency != 5 && frequency != 8 && frequency != 10) return error(QStringLiteral("激光频率无效"));
        for (const auto *key : {"widthIndex", "frequencyKhz", "powerPercent"})
            payload.insert(QLatin1StringView(key), args.value(QLatin1StringView(key)));
    } else if (op != "stop" && op != "refreshWidths") return error(QStringLiteral("激光参数值无效"));
    business_(payload);
    return accepted();
}

void Assembly::event(QJsonObject message)
{
    const auto type = message.value("type").toString();
    const auto source = message.value("device").toString();
    if ((source == "temperature" || source == "laser") && pages_.contains(source)) {
        auto &page = pages_.at(source);
        if (type == "state") {
            const auto phase = message.value("phase");
            const bool phaseChanged = page.state.value("phase") != phase;
            if (!message.contains("widths")) message.insert("widths", QJsonArray{});
            page.state = message;
            if (phaseChanged) {
                devices_.at(source).insert("phase", phase);
                total_->event(state());
            }
            if (source == "temperature") {
                thermalReportsPending_ = !phaseChanged && phase == QJsonValue("online");
                if (thermalReportsPending_) return;
            }
        } else if (type == "sample" && source == "temperature") {
            QJsonObject round{{"type", "round"}, {"sample", message}};
            if (thermalReportsPending_) round.insert("state", page.state);
            thermalReportsPending_ = false;
            page.endpoint->event(round);
            return;
        } else if (type == "log" || type == "error") {
            logs_ = appendLog(logs_, message.value("message"));
            total_->event(state());
        }
        page.endpoint->event(message);
        return;
    }
    const auto gimbalPage = pages_.find("gimbal");
    if (type == "gimbalResult") {
        gimbalExchange_.finish(std::move(message));
        return;
    }
    if (type == "gimbalMounting") {
        mounting_ = message.value("mounting");
        if (gimbalPage != pages_.end()) gimbalPage->second.endpoint->event(gimbalControl());
        return;
    }
    if (type == "sample") {
        if (gimbalPage != pages_.end()) gimbalPage->second.endpoint->event(message);
        return;
    }
    if (type == "device") {
        const auto it = devices_.find(message.value("device").toString());
        if (it == devices_.end()) return;
        if (it->first == "cdl5" && message.value("holder").toString().isEmpty())
            manualCapture_ = false;
        message.remove("type");
        message.remove("device");
        it->second = merged(std::move(it->second), message);
        if (source == "gimbal" && gimbalPage != pages_.end())
            gimbalPage->second.endpoint->event(gimbalControl());
        for (const auto &[id, task] : tasks_) total_->event(taskState(id));
    } else if (type == "captureState") {
        message.insert("type", "state");
        message.insert("available", devices_.at("cdl5").value("phase") == QJsonValue("online"));
        capture_ = std::move(message);
        if (cdl5_) cdl5_->event(capture_);
        return;
    } else if (type == "connectionError") {
        if (source == "cdl5" && cdl5_) cdl5_->event(message);
        else if (auto page = pages_.find(source); page != pages_.end()) page->second.endpoint->event(message);
        return;
    } else if (type == "log" || type == "error") {
        logs_ = appendLog(logs_, message.value("message"));
    } else if (type == "taskCreated" || type == "taskCreateFailed" || type == "taskState" || type == "taskLog") {
        const auto id = message.value("id").toString();
        if (!tasks_.contains(id)) return;
        auto &task = tasks_.at(id);
        if (type == "taskCreated") {
            task.insert("ready", true);
            task.insert("phase", QStringLiteral("就绪"));
        } else if (type == "taskCreateFailed") task.insert("phase", QStringLiteral("初始化失败"));
        task = merged(std::move(task), message.value("state").toObject());
        task.insert("logs", appendLog(task.value("logs").toArray(), message.value("message")));
        total_->event(taskState(id));
    } else return;
    if (total_) total_->event(state());
}

void Assembly::spectrum(SpectrumMetadata metadata, std::shared_ptr<const SpectrumPacket> packet)
{
    storage_.submit(std::move(metadata), packet);
    if (cdl5_) cdl5_->spectrum(std::move(packet));
}

void Assembly::reportStorage()
{
    if (thermalReportsPending_) {
        thermalReportsPending_ = false;
        auto &thermal = pages_.at("temperature");
        thermal.endpoint->event({{"type", "round"}, {"state", thermal.state}});
    }
    const auto status = storage_.status();
    if (status == previousStorage_) return;
    previousStorage_ = status;
    if (cdl5_ && !status.value("unavailable").toBool()) cdl5_->event(status);
}
} // namespace NativeWorkbench
