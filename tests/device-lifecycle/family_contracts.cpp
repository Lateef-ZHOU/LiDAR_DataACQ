// 独立头编译及族类型关系：两族族基都是纯 C++ 旁支，由模板层与 Device 并列继承。
#include "DAQDevice.h"
#include "GMBDevice.h"
#include <type_traits>
static_assert(!std::derived_from<DAQDeviceBase, QObject>);
static_assert(!std::derived_from<GMBDeviceBase, QObject>);
static_assert(!std::derived_from<DAQDeviceBase, DeviceBase>);
static_assert(!std::derived_from<GMBDeviceBase, DeviceBase>);
static_assert(std::is_abstract_v<DAQDeviceBase> && std::is_abstract_v<GMBDeviceBase>);
