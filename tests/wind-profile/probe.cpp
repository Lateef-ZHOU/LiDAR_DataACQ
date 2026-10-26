#include "Algorithm/Wind/WindProfile.h"
#include "Algorithm/Sim/WindField.h"
#include "Algorithm/Sim/LidarForward.h"
#include "Acquisition/AcqSaver.h"
#include <array>
#include <cstdio>
#include <stdexcept>
#include <type_traits>
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QThread>

namespace {
void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
bool close(double a, double b) { return std::abs(a - b) < 1e-9; }
VerticalWindProfilePtr frameAt(RxTime at, double speed)
{
    return std::make_shared<const VerticalWindProfileUnit>(at, 30.0, 60.0,
        std::vector<LinAlg::Vec3>{{speed, 0, 1}, {speed, 0, 1}});
}
QByteArray readSaved(const QTemporaryDir &directory, const QString &name)
{
    QByteArray saved;
    for (int i = 0; i < 200; ++i) {
        QFile file(directory.filePath(name));
        if (file.open(QIODevice::ReadOnly)) saved = file.readAll();
        if (saved.endsWith("}\n") || saved.endsWith("}\r\n")) return saved;
        QThread::msleep(5);
    }
    throw std::runtime_error("wind file did not complete");
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        static_assert(std::is_const_v<VerticalWindProfilePtr::element_type>);
        static_assert(std::same_as<decltype(VerticalWindProfileUnit::winds), std::vector<LinAlg::Vec3>>);
        const RxTime at = RxTime(std::chrono::seconds(1700000000)) + RxTime::duration(1234567);
        // 真反演：四束沿东、北、西、南，已知 (u,v,w) = (3,-4,1)。
        std::array<WindProfile::Input, 4> beams;
        for (int i = 0; i < 4; ++i) {
            const WorldModel direction(90.0 * i, 60.0);
            const double radial = LinAlg::Vec3::dot(LidarForward::beamVector(direction), {3, -4, 1});
            beams[i] = {direction, QVector<double>(3, radial)};
        }
        const auto real = WindProfile::Calc(beams, 60, at);
        require(real && real->at == at && real->winds.size() == 3, "real product lost type, shape or exact timestamp");
        for (std::size_t i = 0; i < real->winds.size(); ++i) {
            const auto &wind = real->winds[i];
            require(close(real->heightAt(i), (static_cast<double>(i) + 1) * 60 * std::sin(std::numbers::pi / 3)), "height grid changed");
            require(wind && close(wind.x(), 3) && close(wind.y(), -4) && close(wind.z(), 1), "ENU inversion changed");
        }
        require(close(real->startHeightM, real->heightAt(0))
            && close(real->heightStepM, 60 * std::sin(std::numbers::pi / 3)), "grid start or step changed");
        beams[1].ws[1] = std::numeric_limits<double>::quiet_NaN();
        const auto invalid = WindProfile::Calc(beams, 60, at);
        require(invalid && !invalid->winds[1] && std::isfinite(invalid->heightAt(1)), "missing wind lost height or validity");
        require(!invalid->windAt((invalid->heightAt(0) + invalid->heightAt(1)) / 2), "missing neighbor was interpolated as calm");
        require(static_cast<bool>(invalid->windAt(invalid->startHeightM)), "exact valid endpoint poisoned by neighbor");
        beams[0].dir.reset();
        require(!WindProfile::Calc(beams, 60, at), "unknown direction was accepted");

        // 均匀高度网格：节点、半格、边界外、单点和空帧；无角度插值。
        const auto field = WindField::linearShear({at, 0, 100, std::vector<LinAlg::Vec3>(2)}, 10, 0, 10, -200, 100);
        const auto low = field.windAt(0), high = field.windAt(100), sample = field.windAt(50);
        require(close(sample.x(), (low.x() + high.x()) / 2)
            && close(sample.y(), (low.y() + high.y()) / 2), "cross-north ENU interpolation changed");
        require(close(field.windAt(-1).x(), low.x()) && close(field.windAt(101).x(), high.x()), "endpoint extension changed");
        const VerticalWindProfileUnit grid{at, 30, 30, {{1, 2, 3}, {5, 6, 7}, {9, 10, 11}}};
        require(close(grid.windAt(45).x(), 3) && close(grid.windAt(60).y(), 6)
            && close(grid.windAt(75).z(), 9), "uniform grid index or fraction wrong");
        const VerticalWindProfileUnit hole{at, 30, 30, {{1, 2, 3}, {5, 6, 7}, LinAlg::Vec3::Empty()}};
        require(close(hole.windAt(60).x(), 5) && !hole.windAt(61), "exact node must not interpolate missing next sample");
        const VerticalWindProfileUnit fractional{at, 0, 0.1,
            {LinAlg::Vec3::Empty(), LinAlg::Vec3::Empty(), LinAlg::Vec3::Empty(), {5, 6, 7}, LinAlg::Vec3::Empty()}};
        require(close(fractional.windAt(fractional.heightAt(3)).x(), 5), "decimal grid rounding poisoned exact valid node");
        const auto single = WindField::uniform({at, 0, 60, std::vector<LinAlg::Vec3>(1)}, 0, 0, 0);
        require(single.hasValidGrid() && single.heightAt(0) == 0 && single.windAt(-100)
            && single.windAt(100).norm2() == 0, "single calm sample confused with missing data");
        require(single.heightStepM == 60, "single sample lost its physical grid spacing");
        const VerticalWindProfileUnit empty{at, 0, 0, {}};
        const VerticalWindProfileUnit reversed{at, 10, -10, {{1, 2, 3}, {1, 2, 3}}};
        const VerticalWindProfileUnit flat{at, 10, 0, {{1, 2, 3}, {1, 2, 3}}};
        require(!empty.windAt(0) && !reversed.windAt(5) && !flat.windAt(10)
            && !grid.windAt(std::numeric_limits<double>::quiet_NaN()), "invalid grid/query accepted");
        const VerticalWindProfileUnit invalidSingle{at, 10, 0, {{1, 2, 3}}};
        const VerticalWindProfileUnit infiniteStep{at, 10, std::numeric_limits<double>::infinity(), {{1, 2, 3}}};
        require(!invalidSingle.hasValidGrid() && !invalidSingle.windAt(10) && !infiniteStep.windAt(10),
            "single sample bypassed positive finite spacing contract");
        require(!WindField::linearShear(grid, 10, 0, 10, 0, 0).winds.front(), "zero shear height accepted");
        const VerticalWindProfilePtr simulated = std::make_shared<const VerticalWindProfileUnit>(grid);
        const WorldModel east(90, 0), up(0, 90);
        require(close(LidarForward::radialWind(*simulated, east, 60, 0), 1)
            && close(LidarForward::radialWind(*simulated, up, 60, 0), 7), "radial projection lost ENU convention");

        // 环只接份额：覆盖、持有者释放和环销毁均不得损坏已经交出的帧。
        VerticalWindProfilePtr retained;
        std::weak_ptr<const VerticalWindProfileUnit> expired;
        {
            VerticalWindProfileHistory history(3);
            auto first = frameAt(at, 1);
            expired = first;
            const auto *data = first->winds.data();
            history.append(first);
            require(history.latest().get() == first.get() && history.latest()->winds.data() == data, "history copied profile payload");
            retained = history.latest();
            first.reset();
            for (int i = 2; i <= 5; ++i) history.append(frameAt(at + std::chrono::seconds(i), i));
            require(history.size() == 3 && history.at(0)->winds[0].x() == 3
                && history.at(2)->winds[0].x() == 5, "ring overwrite order wrong");
            require(retained->winds.data() == data && retained->winds[0].x() == 1, "overwriting slot modified retained frame");
        }
        require(!expired.expired() && retained->at == at, "frame did not outlive history");
        retained.reset();
        require(expired.expired(), "discarded frame still retained");

        // 落盘继续保持已有 JSON 字段和数值格式，异步保存自身持有同一帧。
        QTemporaryDir directory;
        require(directory.isValid(), "temporary directory failed");
        AcqSaver::saveWindProfile(real, QDir(directory.path()), "known", "TEST");
        const auto saved = readSaved(directory, "Windprofile/TEST_known.txt");
        const auto json = QJsonDocument::fromJson(saved).object();
        require(json.size() == 5 && json["HSpeed"].toArray().size() == 3
            && close(json["HSpeed"].toArray()[0].toDouble(), 5)
            && close(json["VSpeed"].toArray()[0].toDouble(), 1)
            && json["High"].toArray().size() == 3
            && std::abs(json["High"].toArray()[2].toDouble() - real->heightAt(real->winds.size() - 1)) < 0.0001
            && std::abs(json["HDir"].toArray()[0].toDouble() - 323.130102354156) < 0.0001
            && json["Date"].isString(), "saved profile format changed");
        AcqSaver::saveWindProfile(invalid, QDir(directory.path()), "missing", "TEST");
        auto missingText = readSaved(directory, "Windprofile/TEST_missing.txt");
        require(missingText.count("NaN") == 3, "missing vector must save all three wind quantities as NaN");
        const auto missingJson = QJsonDocument::fromJson(missingText.replace("NaN", "null")).object();
        require(missingJson["High"].toArray()[1].isDouble()
            && missingJson["HSpeed"].toArray()[1].isNull()
            && missingJson["HDir"].toArray()[1].isNull()
            && missingJson["VSpeed"].toArray()[1].isNull(), "missing sample lost its height or became zero wind");
        std::puts("PASS: typed products, inversion, virtual interpolation, immutable history and saving");
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
