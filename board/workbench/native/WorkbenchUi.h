#pragma once

#include "Cdsp.h"
#include "SpectrumStorage.h"
#include <Lidar/UI/WSCore.h>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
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

class Assembly {
public:
    using Business = std::function<void(const QJsonObject &)>;
    Assembly(QString installedHttp, QString workbenchPublic, QString nativeCdl5Js,
             std::uint16_t totalPort, std::uint16_t cdl5Port, Business business,
             QString spectrumRoot = {}, bool requireEmmc = true);
    Assembly(const Assembly &) = delete;
    Assembly &operator=(const Assembly &) = delete;

    std::vector<Lidar::UI::UiEndpoint> endpoints(QObject &owner) const;
    void event(QJsonObject message);
    void spectrum(SpectrumMetadata metadata, std::shared_ptr<const SpectrumPacket> packet);
    void reportStorage();

private:
    QJsonObject totalCommand(const Lidar::UI::Command &command);
    QJsonObject cdl5Command(const Lidar::UI::Command &command);
    QJsonObject state() const;
    QJsonObject taskState(const QString &id) const;
    QString busyReason() const;

    const Business business_;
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
};

} // namespace NativeWorkbench
