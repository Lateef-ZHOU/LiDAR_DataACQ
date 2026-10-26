// 独立头编译及族类型关系：线程由 DAQ 族本身提供，设备机制由组合持有。
#include "Device/DAQ/DAQDevice.h"
#include "Device/GMB/GMBDevice.h"
#include <type_traits>
static_assert(std::derived_from<DAQDeviceBase, QThread>);
static_assert(std::derived_from<GMBDeviceBase, QObject>);
static_assert(!std::derived_from<DAQDeviceBase, DeviceBase>);
static_assert(!std::derived_from<GMBDeviceBase, DeviceBase>);
static_assert(std::is_abstract_v<DAQDeviceBase> && std::is_abstract_v<GMBDeviceBase>);
