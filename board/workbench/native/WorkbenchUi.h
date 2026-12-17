#pragma once

#include "Cdsp.h"
#include "GimbalExchange.h"
#include "SpectrumStorage.h"
#include <Lidar/UI/WSCore.h>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <map>
#include <memory>
#include <vector>

namespace NativeWorkbench {

class Endpoint : public Lidar::UI::UICoreBase {
public:
    using Receive = std::function<QJsonObject(const Lidar::UI::Command &)>;
    Endpoint(Lidar::UI::Assets assets, Receive receive);
    void onCommand(Lidar::UI::Command command) override;
    void event(const QJsonObject &message) const;
    void spectrum(std::shared_ptr<const SpectrumPacket> packet) const;
private:
    const Receive receive_;
};

struct DevicePorts {
    std::uint16_t gimbal = 0;
    std::uint16_t temperature = 0;
    std::uint16_t laser = 0;
};

class Assembly {
public:
    using Enumerate = std::function<QJsonArray(const QString &)>;
    using Business = std::function<void(const QJsonObject &)>;
    Assembly(QString installedHttp, QString workbenchPublic, QString nativeCdl5Js,
             std::uint16_t totalPort, std::uint16_t cdl5Port, Business business,
             QString spectrumRoot = {}, bool requireEmmc = true, DevicePorts pages = {}, QStringList unavailable = {},
             Enumerate enumerate = {});
    Assembly(Lidar::UI::Assets gimbalAssets, std::uint16_t gimbalPort, Business business,
             Enumerate enumerate = {});
    Assembly(const Assembly &) = delete;
    Assembly &operator=(const Assembly &) = delete;

    std::vector<Lidar::UI::UiEndpoint> endpoints(QObject &owner) const;
    void event(QJsonObject message);
    void spectrum(SpectrumMetadata metadata, std::shared_ptr<const SpectrumPacket> packet);
    void reportStorage();

private:
    QJsonObject totalCommand(const Lidar::UI::Command &command);
    QJsonObject cdl5Command(const Lidar::UI::Command &command);
    QJsonObject auxiliaryCommand(const QString &id, const Lidar::UI::Command &command);
    QJsonObject connectionCommand(const QString &id, const QString &op, const QJsonObject &args);
    QJsonObject connectionState(const QString &id) const;
    QJsonObject gimbalControl() const;
    QJsonObject state() const;
    QJsonObject taskState(const QString &id) const;
    QString busyReason() const;

    void addDevicePage(QString id, QString name, std::uint16_t port, Lidar::UI::Assets assets);
    const Business business_;
    const Enumerate enumerate_;
    const QStringList unavailable_;
    std::map<QString, QJsonObject> devices_;
    std::map<QString, QJsonObject> tasks_;
    QJsonArray logs_;
    QJsonObject capture_{{"type", "state"}, {"phase", "offline"}, {"available", false}};
    bool manualCapture_ = false;
    SpectrumStorage storage_;
    QJsonObject previousStorage_;
    const std::uint16_t totalPort_;
    const std::uint16_t cdl5Port_;
    const std::shared_ptr<Endpoint> total_;
    const std::shared_ptr<Endpoint> cdl5_;
    struct DevicePage {
        std::uint16_t port;
        std::shared_ptr<Endpoint> endpoint;
        QJsonObject state;
    };
    std::map<QString, DevicePage> pages_;
    GimbalExchange gimbalExchange_;
    QJsonValue mounting_{QJsonValue::Null};
    bool thermalReportsPending_ = false;
};

} // namespace NativeWorkbench

