#pragma once

#include <PcapInterfaces.h>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <optional>

namespace NativeWorkbench {

inline QJsonArray pcapConnections()
{
    QJsonArray result;
    for (const auto &adapter : availableInterfaces()) {
        const auto id = QString::fromStdString(adapter.pcapDeviceName);
        const auto name = QString::fromStdString(adapter.friendlyName);
        result.append(QJsonObject{{"id", id}, {"label", name.isEmpty() ? QStringLiteral("未命名网卡") : name}});
    }
    return result;
}

// Look up the exact current ID for its local MAC, never reuse a row number or a
// cached selection list. A vanished adapter fails instead of selecting another.
inline std::optional<NetworkInterfaceInfo> pcapConnection(const QString &id)
{
    if (id.isEmpty()) return std::nullopt;
    for (auto &adapter : availableInterfaces())
        if (QString::fromStdString(adapter.pcapDeviceName) == id) return std::move(adapter);
    return std::nullopt;
}

} // namespace NativeWorkbench
