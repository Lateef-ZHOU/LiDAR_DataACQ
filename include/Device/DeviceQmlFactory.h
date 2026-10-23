#pragma once
#include <concepts>
#include <type_traits>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>
#include "Device/DAQ/Hfnl/HfnlDevice.h"
#include "Device/DAQ/LidarQ/LidarQDevice.h"
#include "Device/DAQ/Sim/SimCardDevice.h"
#include "Device/GMB/Mczt/McztDevice.h"
#include "Device/GMB/Sqaf/SqafDevice.h"
#include "Device/GMB/Sim/SimGimbalDevice.h"

// QML 官邸按需创建自己的 final 业务对象；工厂不持有设备、不保存设备名单。
// final 类型仅登记为属性类型；创建经此工厂完成，并归属具体 QML 官邸。
class DeviceQmlFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    Q_INVOKABLE SqafDevice *sqaf(QObject *owner) const { return make<SqafDevice, GMBDeviceBase>(owner); }
    Q_INVOKABLE McztDevice *mczt(QObject *owner) const { return make<McztDevice, GMBDeviceBase>(owner); }
    Q_INVOKABLE SimGimbalDevice *simGimbal(QObject *owner) const { return make<SimGimbalDevice, GMBDeviceBase>(owner); }
    Q_INVOKABLE HfnlDevice *hfnl(QObject *owner) const { return make<HfnlDevice, DAQDeviceBase>(owner); }
    Q_INVOKABLE LidarQ450x200Device *lidarQ450(QObject *owner) const { return make<LidarQ450x200Device, DAQDeviceBase>(owner); }
    Q_INVOKABLE LidarQ640x128Device *lidarQ640(QObject *owner) const { return make<LidarQ640x128Device, DAQDeviceBase>(owner); }
    Q_INVOKABLE SimCardDevice *simCard(QObject *owner) const
    {
        static_assert(std::derived_from<SimCardDevice, DeviceBase> && std::derived_from<SimCardDevice, DAQDeviceBase>
                      && std::is_final_v<SimCardDevice>);
        if (!owner) return nullptr;
        auto *device = new SimCardDevice({}, owner);
        QQmlEngine::setObjectOwnership(device, QQmlEngine::CppOwnership);
        return device;
    }
private:
    template<class T, class Family>
        requires std::derived_from<T, DeviceBase> && std::derived_from<T, Family> && std::is_final_v<T>
    static T *make(QObject *owner)
    {
        if (!owner) return nullptr;
        auto *device = new T(owner);
        QQmlEngine::setObjectOwnership(device, QQmlEngine::CppOwnership);
        return device;
    }
};
