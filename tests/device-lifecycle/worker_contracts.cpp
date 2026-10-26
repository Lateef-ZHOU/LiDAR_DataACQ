// 首个且唯一的项目头：同时检查 DAQWorker 的直接依赖是否齐全。
#include "Device/DAQ/DAQWorker.h"
#include <type_traits>

namespace {

// 消费端不创建或喂入 Collector，无需提供原型及运行实例工厂。
struct ConsumeOnlyCollector : DAQCollector {};
struct PrivateDAQCollector : private DAQCollector {};

template <typename C>
concept WorkerAccepts = requires { typename DAQWorker<C>; };

static_assert(!CollectorLike<ConsumeOnlyCollector> && !DAQCollectorLike<ConsumeOnlyCollector>);
static_assert(WorkerAccepts<ConsumeOnlyCollector> && WorkerAccepts<DAQCollector>);
static_assert(!WorkerAccepts<Collector<QByteArray>> && !WorkerAccepts<int>);
static_assert(!WorkerAccepts<PrivateDAQCollector>);

class ConsumeOnlyWorker final : public DAQWorker<ConsumeOnlyCollector>
{
public:
    void operator()(const std::shared_ptr<const ConsumeOnlyCollector> &) override {}
};
static_assert(!std::is_abstract_v<ConsumeOnlyWorker> && std::is_default_constructible_v<ConsumeOnlyWorker>);
static_assert(std::has_virtual_destructor_v<ConsumeOnlyWorker>);

} // namespace
