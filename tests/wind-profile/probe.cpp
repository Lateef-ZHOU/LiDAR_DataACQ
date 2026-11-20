#include <optional>
#include "DAQFamily/WindProfile.h"
#include "WallClockHistory.h"
#include "LidarForward.h"
#include "RunBase.h" // RxTime
#include <array>
#include <cstdio>
#include <stdexcept>
#include <type_traits>
#include <QCoreApplication>

namespace {
constexpr DAQParams<UniformRangeMapping<0.0, 180.0, 3>> ProfileSpec{
    .wavelengthM = 1.55e-6, .zeroWindMHz = 80,
    .frequencyStartMHz = 0, .frequencyStepMHz = 1,
    .frequencyBinCount = 1,
};
void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
bool close(double a, double b) { return std::abs(a - b) < 1e-9; }
constexpr DAQParams<UniformRangeMapping<30.0, 120.0, 3>> GridSpec{
    .wavelengthM = 1.55e-6, .zeroWindMHz = 80,
    .frequencyStartMHz = 0, .frequencyStepMHz = 1,
    .frequencyBinCount = 1,
};
constexpr DAQParams<UniformRangeMapping<0.0, 0.5, 5>> FractionalSpec{
    .wavelengthM = 1.55e-6, .zeroWindMHz = 80,
    .frequencyStartMHz = 0, .frequencyStepMHz = 1,
    .frequencyBinCount = 1,
};
constexpr DAQParams<UniformRangeMapping<0.0, 60.0, 1>> SingleSpec{
    .wavelengthM = 1.55e-6, .zeroWindMHz = 80,
    .frequencyStartMHz = 0, .frequencyStepMHz = 1,
    .frequencyBinCount = 1,
};
using Frame = VerticalWindProfileUnit<GridSpec>;
std::shared_ptr<const Frame> frameAt(RxTime at, double speed)
{
    auto result = std::make_shared<Frame>(at, 90);
    result->fill(LinAlg::Vec3{speed,0,1});
    return result;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        static_assert(std::is_const_v<std::shared_ptr<const Frame>::element_type>);
        static_assert(!std::is_copy_constructible_v<Frame>);
        static_assert(std::same_as<decltype(std::declval<const Frame &>()[0]), const std::optional<LinAlg::Vec3> &>);
        const RxTime at = RxTime(std::chrono::seconds(1700000000)) + RxTime::duration(1234567);
        // 真反演：四束沿东、北、西、南，已知 (u,v,w) = (3,-4,1)。
        std::array<WindProfile::Input<ProfileSpec>, 4> beams;
        for (int i = 0; i < 4; ++i) {
            const WorldModel direction(90.0 * i, 60.0);
            const double radial = LinAlg::Vec3::dot(LidarForward::beamVector(direction), LinAlg::Vec3{3, -4, 1});
            auto speeds = std::make_shared<RadialWind<ProfileSpec>>();
            std::fill(speeds->begin(), speeds->end(), radial);
            beams[i] = {direction, std::move(speeds)};
        }
        const auto real = WindProfile::Calc<ProfileSpec>(beams, at);
        require(real && real->at == at && real->values().size() == 3, "real product lost type, shape or exact timestamp");
        for (std::size_t i = 0; i < real->values().size(); ++i) {
            const auto &wind = real->values()[i];
            require(close((real->heightStartM() + i * real->heightStepM()), static_cast<double>(i) * 60 * std::sin(std::numbers::pi / 3)), "height grid changed");
            require(wind && close(wind->x(), 3) && close(wind->y(), -4) && close(wind->z(), 1), "ENU inversion changed");
        }
        require(close(real->heightStartM(), real->heightStartM())
            && close(real->heightStepM(), 60 * std::sin(std::numbers::pi / 3)), "grid start or step changed");
        auto missing = std::make_shared<RadialWind<ProfileSpec>>();
        std::copy(beams[1].ws->begin(), beams[1].ws->end(), missing->begin());
        (*missing)[1] = std::numeric_limits<double>::quiet_NaN();
        beams[1].ws = std::move(missing);
        const auto invalid = WindProfile::Calc<ProfileSpec>(beams, at);
        require(invalid && !invalid->values()[1] && std::isfinite((invalid->heightStartM() + invalid->heightStepM())), "missing wind lost height or validity");
        beams[0].dir.reset();
        require(!WindProfile::Calc<ProfileSpec>(beams, at), "unknown direction was accepted");

        // 固定网格仍支持节点、半格、覆盖外取端值、缺测与单点。
        auto gridOwner = std::make_shared<Frame>(at, 90);
        auto &grid = *gridOwner;
        grid[0] = LinAlg::Vec3{1,2,3}; grid[1] = LinAlg::Vec3{5,6,7}; grid[2] = LinAlg::Vec3{9,10,11};
        require(close(WindProfile::windAt(grid,45)->x(),3) && close(WindProfile::windAt(grid,60)->y(),6)
            && close(WindProfile::windAt(grid,75)->z(),9), "grid index or fraction changed");
        require(WindProfile::windAt(grid,-100)->x() == 1 && WindProfile::windAt(grid,1000)->z() == 11,
            "endpoint extension changed");
        Frame hole(at,90); hole[0]=grid[0]; hole[1]=grid[1];
        require(WindProfile::windAt(hole,60)->x() == 5 && !WindProfile::windAt(hole,61),
            "exact node interpolated a missing neighbour");
        VerticalWindProfileUnit<FractionalSpec> fractional(at,90);
        fractional[3] = LinAlg::Vec3{5,6,7};
        require(WindProfile::windAt(fractional,3*fractional.heightStepM())->x() == 5,
            "decimal grid rounding poisoned exact valid node");
        VerticalWindProfileUnit<SingleSpec> single(at,90); single[0]=LinAlg::Vec3::Zeros();
        require(WindProfile::hasValidGrid(single) && WindProfile::windAt(single,-100)->norm2() == 0
            && WindProfile::windAt(single,100)->norm2() == 0 && single.heightStepM() == 60,
            "single calm sample confused with missing data");
        Frame reversed(at,-30), flat(at,0), invalidGrid(at,std::numeric_limits<double>::quiet_NaN());
        require(!WindProfile::windAt(reversed,5) && !WindProfile::windAt(flat,10)
            && !WindProfile::windAt(invalidGrid,10)
            && !WindProfile::windAt(grid,std::numeric_limits<double>::quiet_NaN()), "invalid grid/query accepted");
        const std::shared_ptr<const Frame> simulated = std::move(gridOwner);
        const WorldModel east(90, 0), up(0, 90);
        require(close(LidarForward::radialWind(*simulated, east, 0, 60, 1), 1)
            && close(LidarForward::radialWind(*simulated, up, 0, 60, 1), 7), "radial projection lost ENU convention");

        // 环只接份额：覆盖、持有者释放和环销毁均不得损坏已经交出的帧。
        std::shared_ptr<const Frame> retained;
        std::weak_ptr<const Frame> expired;
        {
            WallClockHistory<std::shared_ptr<const Frame>,
                [](const std::shared_ptr<const Frame> &profile) { return profile->at; }> history(3);
            auto first = frameAt(at, 1);
            expired = first;
            const auto *data = first->data();
            history.append(first);
            require(history.back().get() == first.get() && history.back()->data() == data, "history copied profile payload");
            retained = history.back();
            first.reset();
            for (int i = 2; i <= 5; ++i) history.append(frameAt(at + std::chrono::seconds(i), i));
            require(history.size() == 3 && (*history.at(0))[0]->x() == 3
                && (*history.at(2))[0]->x() == 5, "ring overwrite order wrong");
            require(retained->data() == data && (*retained)[0]->x() == 1, "overwriting slot modified retained frame");
        }
        require(!expired.expired() && retained->at == at, "frame did not outlive history");
        retained.reset();
        require(expired.expired(), "discarded frame still retained");

        std::puts("PASS: typed products, inversion, virtual interpolation and immutable history");
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
