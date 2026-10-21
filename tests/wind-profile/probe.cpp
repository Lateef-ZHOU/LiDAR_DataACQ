#include "Algorithm/Wind/WindProfile.h"
#include "Algorithm/Sim/WindField.h"
#include "Algorithm/Sim/LidarForward.h"
#include "Device/DAQ/AcqSaver.h"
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
    return std::make_shared<const VerticalWindProfileUnit>(at,
        std::vector<WindLayer>{{30, speed, 270, 1}, {90, speed, 270, 1}});
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        static_assert(std::is_const_v<VerticalWindProfilePtr::element_type>);
        static_assert(std::same_as<VerticalWindProfileUnit::second_type, std::vector<WindLayer>>);
        const RxTime at = RxTime(std::chrono::seconds(1700000000)) + RxTime::duration(1234567);
        // 真反演：四束沿东、北、西、南，已知 (u,v,w) = (3,-4,1)。
        std::array<WindProfile::Input, 4> beams;
        for (int i = 0; i < 4; ++i) {
            const WorldModel direction(90.0 * i, 60.0);
            const double radial = LinAlg::Vec3::dot(LidarForward::beamVector(direction), {3, -4, 1});
            beams[i] = {direction, QVector<double>(3, radial)};
        }
        const auto real = WindProfile::Calc(beams, 60, at);
        require(real && real->first == at && real->second.size() == 3, "real product lost type, shape or exact timestamp");
        for (std::size_t i = 0; i < real->second.size(); ++i) {
            const auto &layer = real->second[i];
            require(close(layer.heightM, (static_cast<double>(i) + 1) * 60 * std::sin(std::numbers::pi / 3)), "height grid changed");
            require(close(layer.speed, 5) && close(layer.vertical, 1)
                && close(layer.dirDeg, 323.130102354156), "inversion values changed");
        }
        beams[1].ws[1] = std::numeric_limits<double>::quiet_NaN();
        const auto invalidLayer = WindProfile::Calc(beams, 60, at);
        require(invalidLayer && std::isnan(invalidLayer->second[1].speed)
            && std::isnan(invalidLayer->second[1].vertical)
            && std::isfinite(invalidLayer->second[1].heightM), "missing radial data lost its height or NaN semantics");
        beams[0].dir.reset();
        require(!WindProfile::Calc(beams, 60, at), "unknown direction was accepted");

        // 虚拟层表按 ENU 插值，风向越过 0 度不取错误的角度平均。
        const WindField field = WindField::layered({{100, 10, 350, 1}, {0, 10, 10, -1}, {100, 20, 350, 3}});
        require(field.layers().size() == 2 && field.layers()[1].speed == 20, "duplicate height did not keep last layer");
        const auto sample = field.windAt(50);
        const auto low = field.windAt(0), high = field.windAt(100);
        require(close(sample.x(), (low.x() + high.x()) / 2)
            && close(sample.y(), (low.y() + high.y()) / 2) && close(sample.z(), 1), "ENU interpolation changed");
        const VerticalWindProfilePtr simulated = std::make_shared<const VerticalWindProfileUnit>(at, field.layers());
        require(close(WindField::windAt(simulated->second, 50).x(), sample.x()), "shared profile cannot feed virtual sampling");

        // 环只接份额：覆盖、持有者释放和环销毁均不得损坏已经交出的帧。
        VerticalWindProfilePtr retained;
        std::weak_ptr<const VerticalWindProfileUnit> expired;
        {
            VerticalWindProfileHistory history(3);
            auto first = frameAt(at, 1);
            expired = first;
            const auto *data = first->second.data();
            history.append(first);
            require(history.latest().get() == first.get() && history.latest()->second.data() == data, "history copied profile payload");
            retained = history.latest();
            first.reset();
            for (int i = 2; i <= 5; ++i) history.append(frameAt(at + std::chrono::seconds(i), i));
            require(history.size() == 3 && history.at(0)->second[0].speed == 3
                && history.at(2)->second[0].speed == 5, "ring overwrite order wrong");
            require(retained->second.data() == data && retained->second[0].speed == 1, "overwriting slot modified retained frame");
        }
        require(!expired.expired() && retained->first == at, "frame did not outlive history");
        retained.reset();
        require(expired.expired(), "discarded frame still retained");

        // 落盘继续保持已有 JSON 字段和数值格式，异步保存自身持有同一帧。
        QTemporaryDir directory;
        require(directory.isValid(), "temporary directory failed");
        AcqSaver::saveWindProfile(real, QDir(directory.path()), "known", "TEST");
        QByteArray saved;
        for (int i = 0; i < 200; ++i) {
            QFile file(directory.filePath("Windprofile/TEST_known.txt"));
            if (file.open(QIODevice::ReadOnly)) saved = file.readAll();
            if (saved.endsWith("}\n") || saved.endsWith("}\r\n")) break;
            QThread::msleep(5);
        }
        const auto json = QJsonDocument::fromJson(saved).object();
        require(json.size() == 5 && json["HSpeed"].toArray().size() == 3
            && close(json["HSpeed"].toArray()[0].toDouble(), 5)
            && close(json["VSpeed"].toArray()[0].toDouble(), 1)
            && json["High"].toArray().size() == 3 && json["Date"].isString(), "saved profile format changed");
        std::puts("PASS: typed products, inversion, virtual interpolation, immutable history and saving");
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
