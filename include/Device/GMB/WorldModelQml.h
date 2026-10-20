#pragma once
#include <QMetaType>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include "Algorithm/Geometry/GimbalModel.h"

Q_DECLARE_METATYPE(WorldModel)

// 给原有 WorldModel 注册 QML 值接口；不增加数据成员，几何模型本身不依赖 Qt。
// QML 持有的是姿态值，读取角度和换算目标都不需要回访设备。
class WorldModelQml : private WorldModel
{
    Q_GADGET
    QML_FOREIGN(WorldModel)
    QML_VALUE_TYPE(worldModel)
    QML_EXTENDED(WorldModelQml)
    Q_PROPERTY(double azimuth READ azimuth CONSTANT)
    Q_PROPERTY(double elevation READ elevation CONSTANT)
    Q_PROPERTY(double roll READ roll CONSTANT)
public:
    using WorldModel::azimuth;
    using WorldModel::elevation;
    using WorldModel::roll;

    Q_INVOKABLE QVariantMap gimbalAngles(double azimuth, double elevation) const
    {
        const auto pose = PanTiltModel::fromOrientation(
            toOrientation().inverse() * WorldModel(azimuth, elevation).toOrientation());
        return {{"pan", pose.pan()}, {"tilt", pose.tilt()}};
    }
};
