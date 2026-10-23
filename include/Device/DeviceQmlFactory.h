#pragma once
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>
#include "Device/DAQ/Hfnl/HfnlDevice.h"
#include "Device/DAQ/LidarQ/LidarQDevice.h"
#include "Device/DAQ/Sim/SimCardDevice.h"
#include "Device/GMB/Mczt/McztDevice.h"
#include "Device/GMB/Sqaf/SqafDevice.h"
#include "Device/GMB/Sim/SimGimbalDevice.h"

// QML 官邸按需创建自己的 final 业务对象；工厂不持有设备、不保存设备名单。
// 普通 QML 可创建类型需被 QQmlElement 继承，不能直接登记这些 final 类型。
class DeviceQmlFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    Q_INVOKABLE QObject *sqaf(QObject *owner) const { return make<SqafDevice>(owner); }
    Q_INVOKABLE QObject *mczt(QObject *owner) const { return make<McztDevice>(owner); }
    Q_INVOKABLE QObject *simGimbal(QObject *owner) const { return make<SimGimbalDevice>(owner); }
    Q_INVOKABLE QObject *hfnl(QObject *owner) const { return make<HfnlDevice>(owner); }
    Q_INVOKABLE QObject *lidarQ450(QObject *owner) const { return make<LidarQ450x200Device>(owner); }
    Q_INVOKABLE QObject *lidarQ640(QObject *owner) const { return make<LidarQ640x128Device>(owner); }
    Q_INVOKABLE QObject *simCard(QObject *owner) const
    {
        if (!owner) return nullptr;
        auto *device = new SimCardDevice({}, owner);
        QQmlEngine::setObjectOwnership(device, QQmlEngine::CppOwnership);
        return device;
    }
    // 只在官邸内部取得原有业务模板；对外交创建闭包，不交其中的 C++ 指针。
    Q_INVOKABLE QVariantMap describe(QObject *object) const
    {
        auto *device = qobject_cast<DeviceBase *>(object);
        if (!device) return {};
        QVariantList sections;
        for (const auto &section : device->sectionTemplates()) sections << section.toVariantMap();
        return {{"name", device->displayName()}, {"subtitle", device->subtitle()},
                {"view", device->chartTemplate().toVariantMap()}, {"sections", sections}};
    }
private:
    template<class T> static QObject *make(QObject *owner)
    {
        if (!owner) return nullptr;
        auto *device = new T(owner);
        QQmlEngine::setObjectOwnership(device, QQmlEngine::CppOwnership);
        return device;
    }
};
