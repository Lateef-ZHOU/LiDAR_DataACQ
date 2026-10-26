#pragma once
#include "Device/DAQ/Hfnl/HfnlDevice.h"
#include "Device/DAQ/LidarQ/LidarQDevice.h"
#include "Device/DAQ/Sim/SimCardDevice.h"
#include "Device/GMB/Sim/SimGimbalDevice.h"
#include "Device/GMB/Mczt/McztDevice.h"
#include "Device/GMB/Sqaf/SqafDevice.h"
#include <QMetaObject>
#include <QUrl>
#include <QVariantMap>

// 组件级探针自建输入；生产页面的地址、顺序、隐藏与寿命另由真实 Module 检查。
namespace ProbeViews {
// 仅供组件探针构造输入；生产装配全部在 QML 官邸内声明。
struct Template
{
    QUrl source;
    QVariantMap properties;
    [[nodiscard]] QVariantMap toVariantMap() const
    {
        return {{QStringLiteral("source"), source}, {QStringLiteral("properties"), properties}};
    }
};
inline Template charts(QObject &device)
{
    QString view;
    if (dynamic_cast<GMBDeviceBase *>(&device)) view = "GimbalCharts";
    else if (dynamic_cast<HfnlDevice *>(&device)) view = "ProbeHfnlCharts";
    else if (dynamic_cast<SimCardDevice *>(&device)) view = "ProbeSimCardCharts";
    else view = "ProbeLidarQCharts";
    // 和 QML 一样调用具体官邸的元对象入口，不要求 DeviceBase 提供绘图契约。
    QVariantMap parameters;
    if (!QMetaObject::invokeMethod(&device, "chartParameters", Qt::DirectConnection,
                                   Q_RETURN_ARG(QVariantMap, parameters)))
        qFatal("Prototype device does not expose chartParameters()");
    parameters.insert("device", QVariant::fromValue(static_cast<QObject *>(&device)));
    return {QUrl("qrc:/qt/qml/Lidar/" + (view == "GimbalCharts" ? QStringLiteral("TaskUI/") : QString()) + view + ".qml"), parameters};
}
inline QList<Template> sections(QObject &device)
{
    const QVariantMap params{{"device", QVariant::fromValue(static_cast<QObject *>(&device))}};
    const auto section = [](const QString &name, const QVariantMap &values) {
        const QString prefix = name == "GimbalSection" || name == "DAQControl" || name == "PcapCard"
            ? QStringLiteral("TaskUI/")
            : name.startsWith("Sqaf") ? QStringLiteral("Sqaf/")
            : name.startsWith("Mczt") ? QStringLiteral("Mczt/")
            : name.startsWith("SimGimbal") ? QStringLiteral("SimGimbal/")
            : QStringLiteral("SimCard/");
        return Template{QUrl("qrc:/qt/qml/Lidar/" + prefix + name + ".qml"), values};
    };
    if (auto *g = dynamic_cast<SqafDevice *>(&device))
    {
        const QVariant settings = QVariant::fromValue(g->parent());
        auto positioning = g->positioningParameters();
        positioning.insert("device", params["device"]);
        positioning.insert("settings", settings);
        return {section("SqafConnection", {{"device", params["device"]}, {"settings", settings},
                                          {"parameters", g->connectionParameters()}}),
                section("GimbalSection", positioning),
                section("SqafControl", {{"device", params["device"]}, {"settings", settings},
                                       {"parameters", g->controlParameters()}})};
    }
    if (auto *g = dynamic_cast<McztDevice *>(&device))
    {
        auto positioning = g->positioningParameters();
        positioning.insert("device", params["device"]);
        positioning.insert("settings", QVariant::fromValue(g->parent()));
        auto control = positioning;
        control.insert("parameters", g->controlParameters());
        return {section("PcapCard", {{"device", params["device"]}, {"settings", QVariant::fromValue(g->parent())},
                                    {"parameters", g->connectionParameters()}}),
                section("GimbalSection", positioning), section("McztControl", control)};
    }
    if (auto *g = dynamic_cast<SimGimbalDevice *>(&device))
    {
        const QVariantMap connection{{"device", params["device"]}, {"settings", QVariant::fromValue(g->parent())}};
        auto positioning = g->positioningParameters();
        positioning.insert("device", params["device"]);
        positioning.insert("settings", connection["settings"]);
        auto control = connection;
        control.insert("parameters", g->controlParameters());
        return {section("SimGimbalConnection", connection), section("GimbalSection", positioning),
                section("SimGimbalControl", control)};
    }
    auto control = device.property("acquisitionParameters").toMap();
    control.insert("device", params["device"]);
    if (dynamic_cast<SimCardDevice *>(&device)) return {section("SimCardField", params), section("SimCardControl", control)};
    if (!dynamic_cast<HfnlDevice *>(&device)) control.insert("sendParameters", true);
    return {section("PcapCard", {{"device", params["device"]}, {"settings", QVariant::fromValue(device.parent())},
                                {"parameters", device.property("connectionParameters")}}), section("DAQControl", control)};
}
}
