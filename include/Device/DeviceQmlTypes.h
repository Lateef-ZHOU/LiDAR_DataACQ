#pragma once
#include <QtQml/qqmlregistration.h>
#include "Device/Base/DeviceBase.h"
#include "UI/Chart/ChartTypes.h"

// 应用界面登记后端类型；DeviceCore 只依赖 Qt Core。
struct DeviceBaseQml
{
    Q_GADGET
    QML_FOREIGN(DeviceBase)
    QML_NAMED_ELEMENT(DeviceBase)
    QML_UNCREATABLE("设备公共接口")
};
