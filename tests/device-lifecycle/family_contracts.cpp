// 独立头编译及族类型关系：两族族基都是纯 C++ 旁支，由模板层与 Device 并列继承。
#include "DAQFamily/DAQDevice.h"
#include "GMBFamily/GMBDevice.h"
#include <type_traits>
static_assert(!std::derived_from<DAQFamily, QObject>);
static_assert(!std::derived_from<GMBFamily, QObject>);
static_assert(!std::derived_from<DAQFamily, DeviceBase>);
static_assert(!std::derived_from<GMBFamily, DeviceBase>);
static_assert(std::is_abstract_v<DAQFamily> && std::is_abstract_v<GMBFamily>);
