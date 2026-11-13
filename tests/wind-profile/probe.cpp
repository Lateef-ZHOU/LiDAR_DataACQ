#include <optional>
#include "WindProfile.h"
#include "WallClockHistory.h"
#include "WindField.h"
#include "LidarForward.h"
#include "RunBase.h" // RxTime
#include <array>
#include <cstdio>
#include <stdexcept>
#include <type_traits>
#include <QCoreApplication>

namespace {
struct ProfileSpec {
 static constexpr const char *name = "test";
 static constexpr int rangeGateCount = 3, frequencyBinCount = 1;
 static constexpr double rangeStartM = 0, rangeStepM = 60, frequencyStartMHz = 0, frequencyStepMHz = 1, wavelengthM = 1.55e-6, zeroWindMHz = 80;
};
void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
bool close(double a, double b) { return std::abs(a - b) < 1e-9; }
VerticalWindProfilePtr frameAt(RxTime at, double speed)
{
    return shareWindProfile(std::make_shared<const WindField::Frame>(at, 30.0, 60.0, std::vector<std::optional<LinAlg::Vec3>>{LinAlg::Vec3{speed, 0, 1}, LinAlg::Vec3{speed, 0, 1}}));
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        static_assert(std::is_const_v<VerticalWindProfilePtr::element_type>);
        static_assert(!std::is_copy_constructible_v<WindField::Frame>);
        static_assert(std::same_as<decltype(std::declval<const WindField::Frame &>().winds[0]), const std::optional<LinAlg::Vec3> &>);
        const RxTime at = RxTime(std::chrono::seconds(1700000000)) + RxTime::duration(1234567);
        // 真反演：四束沿东、北、西、南，已知 (u,v,w) = (3,-4,1)。
        std::array<WindProfile::Input, 4> beams;
        for (int i = 0; i < 4; ++i) {
            const WorldModel direction(90.0 * i, 60.0);
            const double radial = LinAlg::Vec3::dot(LidarForward::beamVector(direction), LinAlg::Vec3{3, -4, 1});
            beams[i] = {direction, std::make_shared<const LinearArray<double>>(0.0, 60, std::vector<double>(3, radial))};
        }
        const auto real = shareWindProfile(WindProfile::Calc<ProfileSpec>(beams, at));
        require(real && real->at == at && real->winds.size() == 3, "real product lost type, shape or exact timestamp");
        for (std::size_t i = 0; i < real->winds.size(); ++i) {
            const auto &wind = real->winds[i];
            require(close(real->winds.positionAt(i), static_cast<double>(i) * 60 * std::sin(std::numbers::pi / 3)), "height grid changed");
            require(wind && close(wind->x(), 3) && close(wind->y(), -4) && close(wind->z(), 1), "ENU inversion changed");
        }
        require(close(real->winds.start, real->winds.positionAt(0))
            && close(real->winds.step, 60 * std::sin(std::numbers::pi / 3)), "grid start or step changed");
        auto missing = std::make_shared<LinearArray<double>>(beams[1].ws->start, beams[1].ws->step, std::vector<double>(beams[1].ws->begin(), beams[1].ws->end()));
        (*missing)[1] = std::numeric_limits<double>::quiet_NaN();
        beams[1].ws = std::move(missing);
        const auto invalid = shareWindProfile(WindProfile::Calc<ProfileSpec>(beams, at));
        require(invalid && !invalid->winds[1] && std::isfinite(invalid->winds.positionAt(1)), "missing wind lost height or validity");
        require(!invalid->windAt((invalid->winds.positionAt(0) + invalid->winds.positionAt(1)) / 2), "missing neighbor was interpolated as calm");
        require(static_cast<bool>(invalid->windAt(invalid->winds.start)), "exact valid endpoint poisoned by neighbor");
        beams[0].dir.reset();
        require(!shareWindProfile(WindProfile::Calc<ProfileSpec>(beams, at)), "unknown direction was accepted");

        // 均匀高度网格：节点、半格、边界外、单点和空帧；无角度插值。
        const auto field = WindField::linearShear({at, 0, 100, std::vector<std::optional<LinAlg::Vec3>>(2)}, 10, 0, 10, -200, 100);
        const auto low = field->windAt(0), high = field->windAt(100), sample = field->windAt(50);
        require(close(sample->x(), (low->x() + high->x()) / 2)
            && close(sample->y(), (low->y() + high->y()) / 2), "cross-north ENU interpolation changed");
        require(close(field->windAt(-1)->x(), low->x()) && close(field->windAt(101)->x(), high->x()), "endpoint extension changed");
        auto gridOwner = std::make_shared<WindField::Frame>(at, 30, 30, std::vector<std::optional<LinAlg::Vec3>>{LinAlg::Vec3{1, 2, 3}, LinAlg::Vec3{5, 6, 7}, LinAlg::Vec3{9, 10, 11}});
        auto &grid = *gridOwner;
        require(close(grid.windAt(45)->x(), 3) && close(grid.windAt(60)->y(), 6)
            && close(grid.windAt(75)->z(), 9), "uniform grid index or fraction wrong");
        const WindField::Frame hole{at, 30, 30, std::vector<std::optional<LinAlg::Vec3>>{LinAlg::Vec3{1, 2, 3}, LinAlg::Vec3{5, 6, 7}, std::nullopt}};
        require(close(hole.windAt(60)->x(), 5) && !hole.windAt(61), "exact node must not interpolate missing next sample");
        const WindField::Frame fractional{at, 0, 0.1, std::vector<std::optional<LinAlg::Vec3>>{std::nullopt, std::nullopt, std::nullopt, LinAlg::Vec3{5, 6, 7}, std::nullopt}};
        require(close(fractional.windAt(fractional.winds.positionAt(3))->x(), 5), "decimal grid rounding poisoned exact valid node");
        const auto single = WindField::uniform({at, 0, 60, std::vector<std::optional<LinAlg::Vec3>>(1)}, 0, 0, 0);
        require(single->hasValidGrid() && single->winds.positionAt(0) == 0 && single->windAt(-100)
            && single->windAt(100)->norm2() == 0, "single calm sample confused with missing data");
        require(single->winds.step == 60, "single sample lost its physical grid spacing");
        const WindField::Frame empty{at, 0, 0, std::vector<std::optional<LinAlg::Vec3>>{}};
        const WindField::Frame reversed{at, 10, -10, std::vector<std::optional<LinAlg::Vec3>>{LinAlg::Vec3{1, 2, 3}, LinAlg::Vec3{1, 2, 3}}};
        const WindField::Frame flat{at, 10, 0, std::vector<std::optional<LinAlg::Vec3>>{LinAlg::Vec3{1, 2, 3}, LinAlg::Vec3{1, 2, 3}}};
        require(!empty.windAt(0) && !reversed.windAt(5) && !flat.windAt(10)
            && !grid.windAt(std::numeric_limits<double>::quiet_NaN()), "invalid grid/query accepted");
        const WindField::Frame invalidSingle{at, 10, 0, std::vector<std::optional<LinAlg::Vec3>>{LinAlg::Vec3{1, 2, 3}}};
        const WindField::Frame infiniteStep{at, 10, std::numeric_limits<double>::infinity(), std::vector<std::optional<LinAlg::Vec3>>{LinAlg::Vec3{1, 2, 3}}};
        require(!invalidSingle.hasValidGrid() && !invalidSingle.windAt(10) && !infiniteStep.windAt(10),
            "single sample bypassed positive finite spacing contract");
        require(!WindField::linearShear(grid, 10, 0, 10, 0, 0)->winds.front(), "zero shear height accepted");
        const VerticalWindProfilePtr simulated = shareWindProfile(std::shared_ptr<const WindField::Frame>(std::move(gridOwner)));
        const WorldModel east(90, 0), up(0, 90);
        require(close(LidarForward::radialWind(*simulated, east, 0, 60, 1), 1)
            && close(LidarForward::radialWind(*simulated, up, 0, 60, 1), 7), "radial projection lost ENU convention");

        // 环只接份额：覆盖、持有者释放和环销毁均不得损坏已经交出的帧。
        VerticalWindProfilePtr retained;
        std::weak_ptr<const WindProfileView> expired;
        {
            WallClockHistory<VerticalWindProfilePtr,
                [](const VerticalWindProfilePtr &profile) { return profile->at; }> history(3);
            auto first = frameAt(at, 1);
            expired = first;
            const auto *data = first->winds.data();
            history.append(first);
            require(history.back().get() == first.get() && history.back()->winds.data() == data, "history copied profile payload");
            retained = history.back();
            first.reset();
            for (int i = 2; i <= 5; ++i) history.append(frameAt(at + std::chrono::seconds(i), i));
            require(history.size() == 3 && history.at(0)->winds[0]->x() == 3
                && history.at(2)->winds[0]->x() == 5, "ring overwrite order wrong");
            require(retained->winds.data() == data && retained->winds[0]->x() == 1, "overwriting slot modified retained frame");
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
