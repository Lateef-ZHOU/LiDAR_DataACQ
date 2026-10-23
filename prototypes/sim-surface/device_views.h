#pragma once
#include "Device/DeviceQmlFactory.h"
#include "UI/QmlTemplate.h"

// 组件级探针自建输入；生产页面的地址、顺序、隐藏与寿命另由真实 Module 检查。
namespace ProbeViews {
inline QmlTemplate charts(DeviceBase &device)
{
    QString view;
    if (dynamic_cast<GMBDeviceBase *>(&device)) view = "GimbalCharts";
    else if (dynamic_cast<HfnlDevice *>(&device)) view = "HfnlCharts";
    else if (dynamic_cast<SimCardDevice *>(&device)) view = "SimCardCharts";
    else view = "LidarQCharts";
    auto parameters = device.chartParameters();
    parameters.insert("device", QVariant::fromValue(static_cast<QObject *>(&device)));
    return {QUrl("qrc:/qt/qml/Lidar/" + view + ".qml"), parameters};
}
inline QList<QmlTemplate> sections(DeviceBase &device)
{
    const QVariantMap params{{"device", QVariant::fromValue(static_cast<QObject *>(&device))}};
    const auto section = [](const QString &name, const QVariantMap &values) {
        return QmlTemplate{QUrl("qrc:/qt/qml/Lidar/" + name + ".qml"), values};
    };
    const auto gimbal = [&]<class T>(T &g, const QString &connection, const QVariantMap &connectionParams,
                                     const QString &control, bool controlLimits) {
        auto positioning = g.positioningParameters();
        positioning.insert("device", params["device"]);
        positioning.insert("settings", QVariant::fromValue(g.parent()));
        return QList<QmlTemplate>{section(connection, connectionParams), section("GimbalSection", positioning),
            section(control, controlLimits ? positioning : params)};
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
        return {section("PcapCard", {{"net", QVariant::fromValue(static_cast<QObject *>(g->network()))}}),
                section("GimbalSection", positioning), section("McztControl", control)};
    }
    if (auto *g = dynamic_cast<SimGimbalDevice *>(&device)) return gimbal(*g, "SimGimbalConnection", params, "SimGimbalControl", false);
    auto control = device.property("acquisitionParameters").toMap();
    control.insert("device", params["device"]);
    if (dynamic_cast<SimCardDevice *>(&device)) return {section("SimCardField", params), section("SimCardControl", control)};
    if (!dynamic_cast<HfnlDevice *>(&device)) control.insert("sendParameters", true);
    return {section("PcapCard", {{"net", device.property("network")}}), section("DAQControl", control)};
}
}
