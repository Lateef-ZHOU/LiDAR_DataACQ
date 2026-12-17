#pragma once
#include <Lidar/UI/WSCore.h>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <json/reader.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

Lidar::UI::Assets temperatureAssets(const QString &publicDir)
{
    Lidar::UI::Assets assets;
    const auto load = [&](const char *route, const char *name, const char *media) {
        QFile file(QDir(publicDir).filePath(QString::fromLatin1(name)));
        if (!file.open(QIODevice::ReadOnly))
            throw std::runtime_error("missing temperature UI asset: " + file.fileName().toStdString());
        assets.emplace(route, Lidar::UI::Asset{media, file.readAll().toStdString()});
    };
    load("/", "index.html", "text/html; charset=utf-8");
    auto &html = assets.at("/").body;
    const auto tag = html.find("<html");
    if (tag == std::string::npos) throw std::runtime_error("temperature HTML has no root");
    html.insert(tag + 5, " data-native-ui=\"1\"");
    load("/app.js", "app.js", "text/javascript; charset=utf-8");
    load("/style.css", "style.css", "text/css; charset=utf-8");
    load("/trend.js", "trend.js", "text/javascript; charset=utf-8");
    return assets;
}

class NativeTemperatureUi final : public Lidar::UI::UICoreBase {
public:
    using StateReader = std::function<QJsonObject()>;

    explicit NativeTemperatureUi(const QString &publicDir, StateReader read)
        : UICoreBase(temperatureAssets(publicDir)), read_(std::move(read)) {}

    void onCommand(Lidar::UI::Command command) override
    {
        if (command.op == "getState") {
            send(toJson(read_()), command.reply);
        } else {
            Json::Value error(Json::objectValue);
            error["type"] = "error";
            error["code"] = "unknown_op";
            send(std::move(error), command.reply);
        }
    }

    void publish(const QJsonObject &message) const
    {
        send(toJson(message));
    }

    static Lidar::UI::UiEndpoint endpoint(std::uint16_t port,
            std::shared_ptr<NativeTemperatureUi> residence, QObject &business)
    {
        return {port, std::move(residence),
                [owner = QPointer<QObject>(&business)](std::function<void()> callback) {
                    return owner && QMetaObject::invokeMethod(owner.data(), std::move(callback),
                                                              Qt::QueuedConnection);
                }};
    }

private:
    static Json::Value toJson(const QJsonObject &input)
    {
        const auto bytes = QJsonDocument(input).toJson(QJsonDocument::Compact);
        Json::CharReaderBuilder builder;
        std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
        Json::Value converted;
        std::string error;
        if (!reader->parse(bytes.constData(), bytes.constData() + bytes.size(), &converted, &error))
            throw std::runtime_error("invalid temperature JSON");
        return converted;
    }

    const StateReader read_;
};

} // namespace
