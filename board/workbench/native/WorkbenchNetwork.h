#pragma once

#include <Lidar/UI/WSCore.h>
#ifdef LIDAR_UICORE_OPERATOR_AUTH
#include <Lidar/UI/OperatorCredentials.h>
#endif
#include <QByteArray>
#include <memory>
#include <stdexcept>

namespace NativeWorkbench {

inline Lidar::UI::NetworkProfile networkFromEnv(std::uint16_t totalPort)
{
    const auto address = qgetenv("LIDAR_UI_BIND");
    const auto authority = qgetenv("LIDAR_UI_AUTHORITY");
    const auto cert = qgetenv("LIDAR_UI_CERT");
    const auto key = qgetenv("LIDAR_UI_KEY");
    const auto auth = qgetenv("LIDAR_UI_OPERATORS");
    const auto preflightPeer = qgetenv("LIDAR_UI_HTTP_PREFLIGHT_PEER");
    const auto controlPeer = qgetenv("LIDAR_UI_HTTP_CONTROL_PEER");
    const auto redirect = qgetenv("LIDAR_UI_HTTP_REDIRECT_PORT");
    if (!preflightPeer.isEmpty() || !controlPeer.isEmpty() || !redirect.isEmpty()) {
        if (address.isEmpty() || authority.isEmpty() || !cert.isEmpty() || !key.isEmpty() || !auth.isEmpty() ||
            preflightPeer.isEmpty() == controlPeer.isEmpty() || (!redirect.isEmpty() && controlPeer.isEmpty()))
            throw std::runtime_error("trusted HTTP requires one explicit profile, address, authority and peer; no credentials");
        bool portOk = false;
        const auto entryPort = redirect.toUShort(&portOk);
        if (!redirect.isEmpty() && (!portOk || !entryPort))
            throw std::runtime_error("invalid HTTP entry redirect port");
        const bool readOnly = controlPeer.isEmpty();
        return {address.toStdString(), authority.toStdString(), {}, {}, {},
                (readOnly ? preflightPeer : controlPeer).toStdString(), readOnly, entryPort,
                entryPort == 0 ? std::uint16_t{} : totalPort};
    }
    if (address.isEmpty() && authority.isEmpty() && cert.isEmpty() && key.isEmpty() && auth.isEmpty()) return {};
#ifndef LIDAR_UICORE_OPERATOR_AUTH
    throw std::runtime_error("LAN mode requires a TLS-capable build with LIDAR_UICORE_OPERATOR_AUTH");
#else
    if (address.isEmpty() || authority.isEmpty() || cert.isEmpty() || key.isEmpty() || auth.isEmpty())
        throw std::runtime_error("incomplete TLS operator configuration");
    auto credentials = std::make_shared<const Lidar::UI::OperatorCredentials>(auth.toStdString());
    return {address.toStdString(), authority.toStdString(), cert.toStdString(), key.toStdString(),
            [one = std::move(credentials)](bool tls, std::string_view header) {
                return one->authorize(tls, header);
            }};
#endif
}

} // namespace NativeWorkbench
