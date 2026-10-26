#pragma once
#include "Device/DAQ/Hfnl/HfnlDevice.h"
#include "Device/DAQ/LidarQ/LidarQDevice.h"
#include "Device/DAQ/Sim/SimCardDevice.h"
#include <QtTest/QTest>
#include <bit>
#include <cstring>

// 从公开收集器/worker 入口进真实报文布局，检查解包、反演、共享及小端 double 文件契约。
template<class Check>
void checkSpectrumData(const QDir &output, Check check)
{
    const RxTime at = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())
                      + std::chrono::microseconds(123456) + RxTime::duration(1);
    const auto checkSaved = [&](const QVector<double> &spec, const QString &session, const QString &tag) {
        QByteArray expected(spec.size() * 8, '\0');
        for (qsizetype i = 0; i < spec.size(); ++i)
            qToLittleEndian(std::bit_cast<quint64>(spec.at(i)), expected.data() + i * 8);
        AcqSaver::saveSpec(output, session, "frame", spec, tag);
        check(qPrintable(session + " " + tag + " saves headerless little-endian doubles"), QTest::qWaitFor([&] {
            QFile saved(output.filePath("Rawspec/" + session + "/" + tag + "_frame.bin"));
            return saved.open(QIODevice::ReadOnly) && saved.readAll() == expected;
        }, 5000));
    };
    HfnlDevice hfnl{nullptr};
    auto processHfnl = makeHfnlProcessor(&hfnl);
    QVector<double> hom, cdl;
    QObject::connect(&hfnl, &HfnlDevice::homSpecReady, &hfnl, [&](QVector<double> data) { hom = std::move(data); });
    QObject::connect(&hfnl, &HfnlDevice::cdlSpecReady, &hfnl, [&](QVector<double> data) { cdl = std::move(data); });
    QByteArray frame(HfnlConfig::allSpecByte, '\0');
    const auto put = [&](int index, quint64 value) {
        const quint64 big = qToBigEndian(value);
        std::memcpy(frame.data() + index * sizeof(big), &big, sizeof(big));
    };
    put(0, (quint64(1) << 20 << 21) | (quint64(1) << 20)); // I=Q=-2^20
    put(1, (quint64(0x1fffff) << 21) | 2); // I=-1, Q=2
    put(HfnlConfig::cdlSpecElementIndex, 0xffffffffffffffffULL); // 有效载荷为低 42 位
    put(HfnlConfig::cdlSpecElementIndex + HfnlConfig::cdlSpecElement - 1, 7);
    auto collector = HfnlCollector::createPrototype(1)->makeSelf();
    processHfnl(collector);
    check("unfinished HOM/CDL collector emits nothing", hom.isEmpty() && cdl.isEmpty());
    collector->feed(frame, at);
    processHfnl(collector);
    // 数值检查也只读，避免非 const 下标/尾元素访问先触发 COW 分离。
    check("HOM signed IQ powers remain exact doubles", hom.size() == 80 * 160
        && hom.at(0) == 2199023255552.0 && hom.at(1) == 5 && hom.at(hom.size() - 1) == 0);
    check("CDL payload mask and row-major tail remain exact doubles", cdl.size() == 400 * 80
        && cdl.at(0) == 4398046511103.0 && cdl.at(1) == 0 && cdl.at(cdl.size() - 1) == 7);
    check("HOM/CDL worker shares Collector double arrays", hom.constData() == collector->constFrame().hom.constData()
        && cdl.constData() == collector->constFrame().cdl.constData());
    checkSaved(hom, "Hfnl-format", "HOM");
    checkSaved(cdl, "Hfnl-format", "CDL");
    VerticalWindProfilePtr homProduct, cdlProduct;
    QObject::connect(&hfnl, &HfnlDevice::homProfileReady, &hfnl,
        [&](VerticalWindProfilePtr value) { homProduct = std::move(value); }, Qt::QueuedConnection);
    QObject::connect(&hfnl, &HfnlDevice::cdlProfileReady, &hfnl,
        [&](VerticalWindProfilePtr value) { cdlProduct = std::move(value); }, Qt::QueuedConnection);
    for (int beam = 0; beam < WindProfile::kBeams; ++beam) {
        auto ready = HfnlCollector::createPrototype(1,
            DAQContext{WorldModel(90.0 * beam, 60), {}, {}, beam == WindProfile::kBeams - 1})->makeSelf();
        ready->feed(frame, at + std::chrono::seconds(beam));
        processHfnl(ready);
    }
    check("HOM/CDL workers queue complete typed profiles with exact last-beam time",
        QTest::qWaitFor([&] { return homProduct && cdlProduct; }, 3000)
        && homProduct->at == at + std::chrono::seconds(3)
        && cdlProduct->at == homProduct->at
        && homProduct->winds.size() == HfnlConfig::homSpecDbin
        && cdlProduct->winds.size() == HfnlConfig::cdlSpecDbin);

    const auto checkLidarQ = [&]<LidarQGeometry geo, typename Worker>() {
        QVector<quint16> words(geo.row * geo.col);
        QVector<double> expected(words.size());
        for (qsizetype i = 0; i < words.size(); ++i) {
            words[i] = static_cast<quint16>(i % 65536);
            expected[i] = words[i];
        }
        auto c = LidarQCollector<geo>::createPrototype()->makeSelf();
        for (int index = 1; index <= geo.packetsPerFrame(); ++index) {
            QByteArray packet(geo.packetSize, '\0');
            std::memcpy(packet.data(), LidarQConfig::HeaderSign, 4);
            qToBigEndian<quint16>(1, packet.data() + LidarQConfig::FrameIdOffset);
            qToBigEndian<quint16>(static_cast<quint16>(index), packet.data() + LidarQConfig::PacketIndexOffset);
            std::memcpy(packet.data() + LidarQConfig::HeaderSize,
                reinterpret_cast<const char *>(words.constData()) + (index - 1) * geo.bytesPerPacket(), geo.bytesPerPacket());
            c->feed(packet, at);
        }
        Worker worker{nullptr};
        auto process = makeLidarQProcessor<geo>(&worker);
        QVector<double> actual;
        QObject::connect(&worker, &Worker::specReady, &worker, [&](QVector<double> data) { actual = std::move(data); });
        process(c);
        check(qPrintable(QString("LidarQ %1x%2 packet stream becomes exact double list").arg(geo.row).arg(geo.col)), actual == expected);
        check(qPrintable(QString("LidarQ %1x%2 worker shares Collector double array").arg(geo.row).arg(geo.col)), actual.constData() == c->constFrame().constData());
        checkSaved(actual, QString("LidarQ%1-format").arg(geo.row), "CDL");
        VerticalWindProfilePtr product;
        QObject::connect(&worker, &Worker::profileReady, &worker,
            [&](VerticalWindProfilePtr value) { product = std::move(value); }, Qt::QueuedConnection);
        for (int beam = 0; beam < WindProfile::kBeams; ++beam) {
            auto ready = LidarQCollector<geo>::createPrototype(LidarQConfig::AccumSecDefault,
                DAQContext{WorldModel(90.0 * beam, 60), {}, {}, beam == WindProfile::kBeams - 1})->makeSelf();
            for (int index = 1; index <= geo.packetsPerFrame(); ++index) {
                QByteArray packet(geo.packetSize, '\0');
                std::memcpy(packet.data(), LidarQConfig::HeaderSign, 4);
                qToBigEndian<quint16>(1, packet.data() + LidarQConfig::FrameIdOffset);
                qToBigEndian<quint16>(static_cast<quint16>(index), packet.data() + LidarQConfig::PacketIndexOffset);
                std::memcpy(packet.data() + LidarQConfig::HeaderSize,
                    reinterpret_cast<const char *>(words.constData()) + (index - 1) * geo.bytesPerPacket(), geo.bytesPerPacket());
                ready->feed(packet, at + std::chrono::seconds(beam));
            }
            process(ready);
        }
        check(qPrintable(QString("LidarQ %1x%2 worker queues typed profile with exact last-beam time").arg(geo.row).arg(geo.col)),
            QTest::qWaitFor([&] { return bool(product); }, 3000)
            && product->at == at + std::chrono::seconds(3)
            && product->winds.size() == static_cast<std::size_t>(geo.row));
        if (geo.row == 450) {
            SimCardDevice sim{{}};
            auto processSim = makeSimCardProcessor(&sim);
            QVector<double> simulated;
            QObject::connect(&sim, &SimCardDevice::specReady, &sim, [&](QVector<double> data) { simulated = std::move(data); });
            auto sc = SimCardCollector::createPrototype(1)->makeSelf();
            sc->feed(SimCardWire::encode(SimCardWire::decode<SimCardWire::Command>(sc->buildStart().first())->requestId)
                + QByteArray(reinterpret_cast<const char *>(words.constData()), words.size() * sizeof(quint16)), at);
            processSim(sc);
            check("virtual and real 450x200 workers emit identical double lists", simulated == expected);
            check("SIM worker shares Collector double array", simulated.constData() == sc->constFrame().constData());
            checkSaved(simulated, "SimCard-format", "SIM");
            VerticalWindProfilePtr simProduct;
            QObject::connect(&sim, &SimCardDevice::profileReady, &sim,
                [&](VerticalWindProfilePtr value) { simProduct = std::move(value); }, Qt::QueuedConnection);
            for (int beam = 0; beam < WindProfile::kBeams; ++beam) {
                auto ready = SimCardCollector::createPrototype(1,
                    DAQContext{WorldModel(90.0 * beam, 60), {}, {}, beam == WindProfile::kBeams - 1})->makeSelf();
                ready->feed(SimCardWire::encode(SimCardWire::decode<SimCardWire::Command>(ready->buildStart().first())->requestId)
                    + QByteArray(reinterpret_cast<const char *>(words.constData()), words.size() * sizeof(quint16)),
                    at + std::chrono::seconds(beam));
                processSim(ready);
            }
            check("SIM worker queues the same complete profile type and exact last-beam time",
                QTest::qWaitFor([&] { return bool(simProduct); }, 3000)
                && simProduct->at == at + std::chrono::seconds(3)
                && simProduct->winds.size() == static_cast<std::size_t>(geo.row));
        }
    };
    checkLidarQ.template operator()<LidarQGeometry::Geo450x200, LidarQ450x200Device>();
    checkLidarQ.template operator()<LidarQGeometry::Geo640x128, LidarQ640x128Device>();
    QVector<double> fractional(80);
    for (int i = 0; i < 80; ++i)
        fractional[i] = 0.125 + 1000.25 * std::exp(-0.5 * std::pow((i - 31.25) / 3.5, 2));
    const auto radial = RadialWind::Calc(fractional, 1, 80, 2, -80);
    const double cnr = 10 * std::log10(std::sqrt(2 * std::numbers::pi) * 1000.25 * 3.5 / (0.125 * 80));
    check("fractional spectrum fit preserves known sub-bin velocity and CNR",
        std::abs(radial.ws[0] + 17.5) < 1e-6 && std::abs(radial.cnr[0] - cnr) < 1e-6);

    checkSaved(fractional, "Fractional-format", "TEST");
}
