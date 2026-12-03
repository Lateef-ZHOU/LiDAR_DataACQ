#include <optional>
#include "DAQFamily/DAQFrames.h"
#include "WallClockHistory.h"
#include "LidarForward.h"
#include "ObjectPolicy.h"
#include "RunBase.h" // RxTime
#include <array>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <type_traits>
#include <QCoreApplication>

namespace {
using ProfileRange = LinearMapping<0.0, 60.0, 3>;
void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
bool close(double a, double b) { return std::abs(a - b) < 1e-9; }
using GridRange = LinearMapping<30.0, 30.0, 3>;
using FractionalRange = LinearMapping<0.0, 0.1, 5>;
using SingleRange = LinearMapping<0.0, 60.0, 1>;
struct DescendingProfileEdges final
{
    static constexpr std::size_t size = 3;
    [[nodiscard]] static consteval std::array<double, size> makeCoordinates() noexcept
    { return {90.0, 60.0, 30.0}; }
};
using DescendingProfileRange = MonotonicTableMapping<DescendingProfileEdges>;
static_assert(ValueObject<DescendingProfileEdges>);
using Frame = WindProfileFrame<GridRange>;
std::shared_ptr<const Frame> frameAt(RxTime at, double speed)
{
    auto result = std::make_shared<Frame>(at, 90);
    result->fill(LinAlg::ColumnVector<3>{speed,0,1});
    return result;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        static_assert(std::is_const_v<std::shared_ptr<const Frame>::element_type>);
        static_assert(!std::is_copy_constructible_v<Frame>);
        static_assert(std::same_as<decltype(std::declval<const Frame &>()[0]), const std::optional<LinAlg::ColumnVector<3>> &>);
        const RxTime at = RxTime(std::chrono::seconds(1700000000)) + RxTime::duration(1234567);
        // 真反演：四束沿东、北、西、南，已知 (u,v,w) = (3,-4,1)。
        std::array<WindProfile::Input<ProfileRange>, 4> beams;
        for (int i = 0; i < 4; ++i) {
            const WorldModel direction(90.0 * i, 60.0);
            const double radial = LinAlg::dot(LidarForward::beamVector(direction), LinAlg::ColumnVector<3>{3, -4, 1});
            auto speeds = std::make_shared<Array1D<ProfileRange>>();
            std::fill(speeds->begin(), speeds->end(), radial);
            beams[i] = {direction, std::move(speeds)};
        }
        const auto real = WindProfile::Calc<ProfileRange>(beams, at);
        require(real && *real == at && real->values().size() == 3, "real product lost type, shape or exact timestamp");
        for (std::size_t i = 0; i < real->values().size(); ++i) {
            const auto &wind = real->values()[i];
            require(close((real->start() + i * real->step()), static_cast<double>(i) * 60 * std::sin(std::numbers::pi / 3)), "height grid changed");
            require(wind && close(wind->operator()(0, 0), 3) && close(wind->operator()(1, 0), -4) && close(wind->operator()(2, 0), 1), "ENU inversion changed");
        }
        require(close(real->start(), real->start())
            && close(real->step(), 60 * std::sin(std::numbers::pi / 3)), "grid start or step changed");
        auto missing = std::make_shared<Array1D<ProfileRange>>();
        std::copy(beams[1].ws->begin(), beams[1].ws->end(), missing->begin());
        (*missing)[1] = std::numeric_limits<double>::quiet_NaN();
        beams[1].ws = std::move(missing);
        const auto invalid = WindProfile::Calc<ProfileRange>(beams, at);
        require(invalid && !invalid->values()[1] && std::isfinite((invalid->start() + invalid->step())), "missing wind lost height or validity");
        beams[0].dir.reset();
        require(!WindProfile::Calc<ProfileRange>(beams, at), "unknown direction was accepted");

        // 固定网格仍支持节点、半格、覆盖外取端值、缺测与单点。
        auto gridOwner = std::make_shared<Frame>(at, 1.0);
        auto &grid = *gridOwner;
        grid[0] = LinAlg::ColumnVector<3>{1,2,3}; grid[1] = LinAlg::ColumnVector<3>{5,6,7}; grid[2] = LinAlg::ColumnVector<3>{9,10,11};
        require(close(LidarForward::windAt(grid,45)->operator()(0, 0),3) && close(LidarForward::windAt(grid,60)->operator()(1, 0),6)
            && close(LidarForward::windAt(grid,75)->operator()(2, 0),9), "grid index or fraction changed");
        require(LidarForward::windAt(grid,-100)->operator()(0, 0) == 1 && LidarForward::windAt(grid,1000)->operator()(2, 0) == 11,
            "endpoint extension changed");
        Frame hole(at,1.0); hole[0]=grid[0]; hole[1]=grid[1];
        require(LidarForward::windAt(hole,60)->operator()(0, 0) == 5 && !LidarForward::windAt(hole,61),
            "exact node interpolated a missing neighbour");
        WindProfileFrame<FractionalRange> fractional(at,1.0);
        fractional[3] = LinAlg::ColumnVector<3>{5,6,7};
        require(LidarForward::windAt(fractional,3*fractional.step())->operator()(0, 0) == 5,
            "decimal grid rounding poisoned exact valid node");
        WindProfileFrame<SingleRange> single(at,1.0); single[0]=LinAlg::ColumnVector<3>{};
        require(LidarForward::hasValidGrid(single) && LinAlg::norm2(*LidarForward::windAt(single,-100)) == 0
            && LinAlg::norm2(*LidarForward::windAt(single,100)) == 0 && single.step() == 60,
            "single calm sample confused with missing data");
        Frame reversed(at,-30), flat(at,0), invalidGrid(at,std::numeric_limits<double>::quiet_NaN());
        reversed[0] = grid[0]; reversed[1] = grid[1]; reversed[2] = grid[2];
        require(LidarForward::hasValidGrid(reversed) && close(LidarForward::windAt(reversed,-1350)->operator()(0, 0),3)
            && LidarForward::windAt(reversed,1000)->operator()(0, 0) == 1, "negative scale interpolation changed");
        WindProfileFrame<DescendingProfileRange> descending(at,1.0);
        descending[0] = grid[0]; descending[1] = grid[1]; descending[2] = grid[2];
        require(close(LidarForward::windAt(descending,45)->operator()(0, 0),7)
            && LidarForward::windAt(descending,100)->operator()(0, 0) == 1
            && LidarForward::windAt(descending,-10)->operator()(0, 0) == 9, "descending mapping lookup changed");
        require(!LidarForward::windAt(flat,10) && !LidarForward::windAt(invalidGrid,10)
            && !LidarForward::windAt(grid,std::numeric_limits<double>::quiet_NaN()), "invalid grid/query accepted");
        const std::shared_ptr<const Frame> simulated = std::move(gridOwner);
        const WorldModel east(90, 0), up(0, 90);
        require(close(LidarForward::radialWind(*simulated, east, 0, 60, 1), 1)
            && close(LidarForward::radialWind(*simulated, up, 0, 60, 1), 7), "radial projection lost ENU convention");

        // 环只接份额：覆盖、持有者释放和环销毁均不得损坏已经交出的帧。
        std::shared_ptr<const Frame> retained;
        std::weak_ptr<const Frame> expired;
        {
            WallClockHistory<WallClockElement<std::shared_ptr<const Frame>>> history(3);
            auto first = frameAt(at, 1);
            expired = first;
            const auto *data = first->data();
            history.append({at, first});
            require(history.back().get() == first.get() && history.back()->data() == data, "history copied profile payload");
            retained = history.back();
            first.reset();
            for (int i = 2; i <= 5; ++i) {
                const auto next = at + std::chrono::seconds(i);
                history.append({next, frameAt(next, i)});
            }
            require(history.size() == 3 && (*history.at(0))[0]->operator()(0, 0) == 3
                && (*history.at(2))[0]->operator()(0, 0) == 5, "ring overwrite order wrong");
            require(retained->data() == data && (*retained)[0]->operator()(0, 0) == 1, "overwriting slot modified retained frame");
        }
        require(!expired.expired() && *retained == at, "frame did not outlive history");
        retained.reset();
        require(expired.expired(), "discarded frame still retained");

        std::puts("PASS: typed products, inversion, virtual interpolation and immutable history");
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
