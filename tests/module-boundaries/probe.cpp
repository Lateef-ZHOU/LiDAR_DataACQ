#include <optional>
#include <chrono>
#include <type_traits>
#include <QCoreApplication>
#include "DeviceCoro.h"
#include "DAQFamily/DAQDevice.h"
#include "GMBFamily/GMBDevice.h"
#include "DAQFamily/DAQFrames.h"
using ProbeRange = LinearMapping<100.0, 25.0, 1>;
using Frame = WindProfileFrame<ProbeRange>;
static_assert(std::is_same_v<RxTime, std::chrono::system_clock::time_point>);
static_assert(std::is_convertible_v<const Frame &, const RxTime &>);
static_assert(!std::is_copy_constructible_v<DeviceLock>);
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto now = std::chrono::system_clock::now();
    Frame frame{now, 1.0};
    frame[0] = LinAlg::ColumnVector<3>{1,2,3};
    if (frame.start() != 100.0 || frame != now) return 1;
    return 0;
}
