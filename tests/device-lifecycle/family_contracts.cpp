// 独立头编译及族类型关系：两族族基都是纯 C++ 旁支，由模板层与 Device 并列继承。
#include "DAQFamily/DAQDevice.h"
#include "GMBFamily/GMBDevice.h"
#include "DeviceCoro.h"
#include "ObjectPolicy.h"
#include <type_traits>
static_assert(!std::derived_from<DAQFamily, QObject>);
static_assert(!std::derived_from<GMBFamily, QObject>);
static_assert(!std::derived_from<DAQFamily, DeviceBase>);
static_assert(!std::derived_from<GMBFamily, DeviceBase>);
static_assert(std::is_abstract_v<DAQFamily> && std::is_abstract_v<GMBFamily>);

static_assert(StationaryObject<DeviceCoro>);
static_assert(StationaryObject<DeviceCoro::promise_type>);
static_assert(StationaryObject<RunAwaiter<DAQFamily>> && StationaryObject<RunAwaiter<GMBFamily>>);

using CoroutineTraits = std::coroutine_traits<DeviceCoro, DAQFamily &, std::shared_ptr<DeviceLock>, DeviceCoro::DeviceList>;
static_assert(ValueObject<CoroutineTraits> && std::same_as<CoroutineTraits::promise_type, DeviceCoro::promise_type>);
static_assert(ValueObject<Request<DAQFamily, 1>> && ValueObject<Request<GMBFamily, 4>>);
static_assert(ValueObject<SingleRequest<DAQFamily>> && ValueObject<SingleRequest<GMBFamily>>);
