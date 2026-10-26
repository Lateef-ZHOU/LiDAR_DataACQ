#pragma once
#include <QtQml/qqmlregistration.h>
#include "Device/Base/DeviceBase.h"
#include "Device/GMB/GMBDevice.h"
#include "Device/DAQ/DAQDevice.h"
#include "UI/Chart/ChartTypes.h"

// 应用界面登记机制与族类型；DeviceCore / TaskCore 只依赖 Qt Core。
struct DeviceBaseQml
{
    Q_GADGET
    QML_FOREIGN(DeviceBase)
    QML_NAMED_ELEMENT(DeviceBase)
    QML_UNCREATABLE("设备公共接口")
};

struct GMBDeviceBaseQml
{
    Q_GADGET
    QML_FOREIGN(GMBDeviceBase)
    QML_NAMED_ELEMENT(GMBDeviceBase)
    QML_UNCREATABLE("设备族公共接口")
};
struct DAQDeviceBaseQml
{
    Q_GADGET
    QML_FOREIGN(DAQDeviceBase)
    QML_NAMED_ELEMENT(DAQDeviceBase)
    QML_UNCREATABLE("设备族公共接口")
};
