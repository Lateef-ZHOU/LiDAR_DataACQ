#include "Device/DAQ/Hfnl/HfnlRunSide.h"
#include "Device/DAQ/LidarQ/LidarQRunSide.h"
#include "Device/DAQ/Sim/SimCardRunSide.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

// 历史头仍可比较；当前入口先建轻量原型，计时仅包含 makeSelf 的运行实例构造。
template<class C, class... Args>
auto prototypeForBenchmark(Args &&...args)
{
    if constexpr (requires { C::createPrototype(std::forward<Args>(args)...); })
        return C::createPrototype(std::forward<Args>(args)...);
    else
        return std::make_shared<const C>(std::forward<Args>(args)...);
}

template<class C>
QList<QByteArray> packetsFor(const C &, const QList<QByteArray> &packets) { return packets; }
QList<QByteArray> packetsFor(const SimCardCollector &collector, const QList<QByteArray> &packets)
{
    const auto command = SimCardWire::decode<SimCardWire::Command>(collector.buildStart().first());
    return {SimCardWire::encode(command->requestId) + packets.first()};
}
// 不调用解包私有口；构造线协议报文在计时外完成。
template<class Factory>
QJsonObject measure(const char *name, Factory make, const QList<QByteArray> &packets)
{
    std::vector<double> construction, feed, packetTimes;
    const auto at = std::chrono::system_clock::now();
    for (int iteration = -10; iteration < 200; ++iteration)
    {
        QElapsedTimer clock; clock.start();
        const auto c = make();
        const double created = static_cast<double>(clock.nsecsElapsed()) / 1000.;
        const auto input = packetsFor(*c, packets);
        clock.restart();
        for (const auto &packet : input) c->feed(packet, at);
        const double fed = static_cast<double>(clock.nsecsElapsed()) / 1000.;
        if (!c->settled()) qFatal("benchmark frame did not complete");
        if (iteration < 0) continue;
        construction.push_back(created); feed.push_back(fed);
        // 单包计时另跑一帧，避免逐包读钟改变上面的整帧计时边界。
        const auto sampled = make();
        for (const auto &packet : packetsFor(*sampled, packets)) {
            clock.restart(); sampled->feed(packet, at);
            packetTimes.push_back(static_cast<double>(clock.nsecsElapsed()) / 1000.);
        }
    }
    const auto stats = [](std::vector<double> values) {
        std::sort(values.begin(), values.end());
        return QJsonObject{{"p50_us", values[values.size() / 2]}, {"p95_us", values[values.size() * 95 / 100]},
                           {"p99_us", values[values.size() * 99 / 100]}, {"max_us", values.back()}};
    };
    return {{"name", name}, {"frames", 200}, {"packets_per_frame", packets.size()},
            {"construction", stats(construction)}, {"frame_feed", stats(feed)}, {"packet_feed", stats(packetTimes)}};
}

template<LidarQGeometry geo>
QJsonObject lidarQ(const char *name)
{
    QList<QByteArray> packets;
    for (int index = 1; index <= geo.packetsPerFrame(); ++index) {
        QByteArray packet(geo.packetSize, '\x37');
        std::memcpy(packet.data(), LidarQConfig::HeaderSign, 4);
        qToBigEndian<quint16>(1, packet.data() + 4);
        qToBigEndian(static_cast<quint16>(index), packet.data() + 6);
        packets.append(std::move(packet));
    }
    return measure(name, [proto = prototypeForBenchmark<LidarQCollector<geo>>()] { return proto->makeSelf(); }, packets);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QList<QByteArray> hfnl;
    for (int offset = 0; offset < HfnlConfig::allSpecByte; offset += 1200)
        hfnl.append(QByteArray(std::min(1200, HfnlConfig::allSpecByte - offset), '\x37'));
    const QJsonArray result{
        measure("HOM_CDL", [proto = prototypeForBenchmark<HfnlCollector>(1)] { return proto->makeSelf(); }, hfnl),
        lidarQ<LidarQGeometry::Geo450x200>("LidarQ450x200"),
        lidarQ<LidarQGeometry::Geo640x128>("LidarQ640x128"),
        measure("SIM", [proto = prototypeForBenchmark<SimCardCollector>(1)] { return proto->makeSelf(); },
                {QByteArray(SimCardConfig::frameBytes, '\x37')})};
    const QByteArray json = QJsonDocument(result).toJson();
    std::fwrite(json.constData(), 1, static_cast<size_t>(json.size()), stdout);
}
