#include "Device/DAQ/DAQCollector.h"
#include "Device/DAQ/Hfnl/HfnlRunSide.h"
#include "Device/DAQ/LidarQ/LidarQRunSide.h"
#include "Device/DAQ/Sim/SimCardRunSide.h"
#include "Device/GMB/GMBCollector.h"
#include "Device/GMB/Sqaf/SqafRunSide.h"
#include "Device/GMB/Mczt/McztRunSide.h"
#include "Device/GMB/Sim/SimGimbalRunSide.h"
#include <QCoreApplication>
#include <QStringList>
#include <array>
#include <chrono>
#include <limits>
#include <thread>
#include <type_traits>

namespace {
void require(bool ok, const char *why) { if (!ok) qFatal("%s", why); }
// 默认化的派生构造必须因漏传上下文而被删除；不以抽象性或析构访问限制冒充该约束。
struct DAQContextConstructionProbe : DAQCollector
{
    DAQContextConstructionProbe() = default;
    explicit DAQContextConstructionProbe(DAQContext context) : DAQCollector(std::move(context)) {}
    bool settled() const override { return false; }
    QList<QByteArray> buildStart() const override { return {}; }
    int timeoutMs() const override { return NoWatchdogMs; }
private:
    void onFeed(const QByteArray &, RxTime) override {}
};
static_assert(!std::is_abstract_v<DAQContextConstructionProbe> && std::is_destructible_v<DAQContextConstructionProbe>);
static_assert(!std::is_default_constructible_v<DAQContextConstructionProbe>);
static_assert(std::is_constructible_v<DAQContextConstructionProbe, DAQContext>);
static_assert(requires { DAQContextConstructionProbe{{}}; }); // 显式空上下文仍可构造。

template<class C> concept HasRawFrame = requires(const C &c) { c.frame(); };
template<class C> concept HasConstFrame = requires(const C &c) { c->constFrame(); };
static_assert(!HasRawFrame<DAQCollector> && !HasConstFrame<DAQCollector>);
static_assert(!HasRawFrame<HfnlCollector> && !HasRawFrame<LidarQ450x200Collector> && !HasRawFrame<SimCardCollector>);
static_assert(std::same_as<decltype(std::declval<const HfnlCollector &>().constFrame()), const HfnlFrame &>);
static_assert(std::same_as<decltype(std::declval<const LidarQ450x200Collector &>().constFrame()), const QVector<double> &>);
static_assert(std::same_as<decltype(std::declval<const SimCardCollector &>().constFrame()), const QVector<double> &>);
template<class C> concept CanFeedConst = requires(const C &c, const typename C::Feed &data) { c.feed(data, RxTime{}); };
template<class C> constexpr bool daqFactoryContract =
    !std::is_constructible_v<C, int> && !std::is_constructible_v<C, int, DAQContext>
    && std::same_as<decltype(C::createPrototype(1)), std::shared_ptr<const C>>
    && std::same_as<decltype(std::declval<const C &>().makeSelf()), std::shared_ptr<C>>
    && !CanFeedConst<C>;
static_assert(daqFactoryContract<HfnlCollector> && daqFactoryContract<LidarQ450x200Collector>
              && daqFactoryContract<LidarQ640x128Collector> && daqFactoryContract<SimCardCollector>);
template<class C> constexpr bool gmbFactoryContract =
    !std::is_constructible_v<C, PanTiltModel, double, std::chrono::milliseconds, QList<QByteArray>, QList<QByteArray>, int>
    && std::same_as<decltype(C::createPrototype(PanTiltModel(10, 20), 0.1, std::chrono::seconds(2), {}, {}, 1000)),
                    std::shared_ptr<const C>>
    && std::same_as<decltype(std::declval<const C &>().makeSelf()), std::shared_ptr<C>>
    && !CanFeedConst<C>;
static_assert(gmbFactoryContract<SqafCollector> && gmbFactoryContract<McztCollector> && gmbFactoryContract<SimGimbalCollector>);

template<class C> concept HasPublicClock = requires { typename C::Clock; };
static_assert(!HasPublicClock<GMBCollector>);
// 使用可正常析构的具体类型检查，避免族基的 protected 析构掩盖复制/移动能力。
template<class C> constexpr bool collectorIdentityContract =
    !std::is_abstract_v<C> && std::is_destructible_v<C>
    && !std::is_copy_constructible_v<C> && !std::is_move_constructible_v<C>
    && !std::is_copy_assignable_v<C> && !std::is_move_assignable_v<C>
    && std::is_copy_constructible_v<std::shared_ptr<const C>> && std::is_move_constructible_v<std::shared_ptr<const C>>
    && std::is_copy_assignable_v<std::shared_ptr<const C>> && std::is_move_assignable_v<std::shared_ptr<const C>>;
static_assert(collectorIdentityContract<HfnlCollector> && collectorIdentityContract<LidarQ450x200Collector>
              && collectorIdentityContract<LidarQ640x128Collector> && collectorIdentityContract<SimCardCollector>);
template<class C> constexpr bool gmbIdentityContract =
    collectorIdentityContract<C> && !HasPublicClock<C> && C::kMinHold == GMBCollector::kMinHold;
static_assert(gmbIdentityContract<SqafCollector> && gmbIdentityContract<McztCollector> && gmbIdentityContract<SimGimbalCollector>);

const RxTime sampleTime = RxTime(std::chrono::seconds(100000)) + std::chrono::microseconds(123456) + RxTime::duration(1);

template<class C>
void gmbFactories()
{
    const auto proto = C::createPrototype(PanTiltModel(10, 20), 0.1, std::chrono::seconds(3), {"start"}, {"stop"}, 4000);
    const auto a = proto->makeSelf(), b = proto->makeSelf();
    require(a.get() != b.get() && a.get() != proto.get() && !a->measured() && !b->measured(), "gimbal attempts are not independent");
    a->feed(PanTiltModel(11, 21), sampleTime);
    const auto retry = a->makeSelf();
    require(a->measured().has_value() && !proto->measured() && !b->measured() && !retry->measured()
        && !retry->settled() && retry->buildStart() == proto->buildStart() && retry->buildStop() == proto->buildStop()
        && retry->timeoutMs() == proto->timeoutMs() && retry->target().pan() == proto->target().pan()
        && retry->target().tilt() == proto->target().tilt(), "gimbal prototype or retry copied observations/lost configuration");
}

void gmbDwell()
{
    // 只测共享族/模板实现，不引入型号协议或生产时钟替身。
    struct DwellModel;
    using C = TypedGMBCollector<DwellModel>;
    const PanTiltModel target(10, 20), inside(10.05, 20.02), outside(30, 40);
    const auto hold = GMBCollector::kMinHold;
    const auto proto = C::createPrototype(target, 0.1, hold, {"start"}, {"stop"}, 10000);
    const auto stopped = proto->makeSelf(), reentered = proto->makeSelf();
    require(!stopped->feed(target, sampleTime) && !reentered->feed(target, sampleTime),
            "first in-range sample completed before the hold elapsed");
    require(!reentered->feed(outside, sampleTime), "out-of-range sample completed an unfinished attempt");

    // 真实单调钟越过等待时长；没有新回报时，单独查询 settled 不能推进完成。
    std::this_thread::sleep_for(hold + std::chrono::milliseconds(100));
    require(!stopped->settled() && !reentered->settled(),
            "elapsed time without a new in-range sample completed an attempt");
    qInfo("PASS: GMB stopped reports do not complete by elapsed time alone");

    // 旧尝试已经进圈且等待足够久：新斗的首个圈内样本仍须从零计时。
    const auto retry = stopped->makeSelf();
    require(retry.get() != stopped.get() && !retry->measured() && !retry->settled(),
            "retry retained observations from an in-range attempt");
    require(!retry->feed(inside, sampleTime), "retry inherited the previous first-hit time");

    // 已过时限的圈外回报不能判齐；随后的圈内回报立即完成，证明出圈没有重置起点。
    require(!reentered->feed(outside, sampleTime) && !reentered->settled(),
            "out-of-range report advanced the last in-range time");
    require(reentered->feed(inside, sampleTime) && reentered->settled(),
            "leaving and reentering the tolerance range reset the accepted waiting interval");
    qInfo("PASS: GMB reentry preserves the first-hit time and requires an in-range report");

    require(stopped->feed(inside, sampleTime), "fresh in-range report did not complete the elapsed attempt");
    const auto completed = stopped->measured();
    require(completed && PanTiltModel::distance(*completed, inside) == 0.0,
            "completed attempt did not retain its finishing sample");
    require(stopped->feed(outside, sampleTime) && stopped->feed(target, sampleTime) && stopped->settled(),
            "completed attempt reopened after further reports");
    const auto frozen = stopped->measured();
    require(frozen && PanTiltModel::distance(*frozen, *completed) == 0.0,
            "completed measured pose was overwritten by a later report");
    qInfo("PASS: GMB completed attempts freeze both completion and measured pose");

    std::this_thread::sleep_for(hold + std::chrono::milliseconds(100));
    require(!retry->settled(), "retry completed without its own finishing report");
    require(retry->feed(target, sampleTime) && retry->settled(),
            "retry did not complete after its own hold and finishing report");
    require(!proto->measured() && !proto->settled(), "dwell collection mutated the read-only prototype");
    qInfo("PASS: GMB retry starts a fresh hold after an in-range attempt");
}

void hfnlData()
{
    // 从独立的有符号 I/Q 输入算期望功率，覆盖极值、符号边界、尾部及无效高位。
    constexpr std::array<qint64, 7> values{-1048576, -1048575, -1, 0, 1, 1048574, 1048575};
    QByteArray storage(HfnlConfig::allSpecByte + 1, '\0');
    char *const bytes = storage.data() + 1; // 特意使用未对齐输入。
    HfnlFrame expected{QVector<double>(HfnlConfig::homSpecElement), QVector<double>(HfnlConfig::cdlSpecElement)};
    for (int i = 0; i < HfnlConfig::homSpecElement; ++i)
    {
        const auto re = values[static_cast<size_t>(i) % values.size()];
        const auto im = values[static_cast<size_t>(i / 7) % values.size()];
        const quint64 word = 0xfffffc0000000000ULL | ((static_cast<quint64>(re) & 0x1fffff) << 21)
            | (static_cast<quint64>(im) & 0x1fffff);
        qToBigEndian(word, bytes + i * 8);
        expected.hom[i] = static_cast<double>(re * re + im * im);
    }
    for (int i = 0; i < HfnlConfig::cdlSpecElement; ++i)
    {
        const quint64 value = (i % 2 == 0) ? 0x3ffffffffffULL - static_cast<quint64>(i) : static_cast<quint64>(i);
        qToBigEndian(value | 0xfffffc0000000000ULL, bytes + (HfnlConfig::homSpecElement + i) * 8);
        expected.cdl[i] = static_cast<double>(value);
    }
    const DAQContext context{WorldModel(10, 20), QDir("."), "HOM-CDL", true};
    const auto proto = HfnlCollector::createPrototype(3, context);
    auto c = proto->makeSelf();
    require(c->constFrame().hom.isEmpty() && c->constFrame().cdl.isEmpty(), "new HOM/CDL collector exposed unfinished arrays");
    for (int size : {0, 1, 7, 9, HfnlConfig::allSpecByte + 8})
        require(!c->feed(QByteArray(size, '\0'), sampleTime), "malformed HOM/CDL input completed frame");
    require(c->frameTime() == RxTime{}, "rejected HOM/CDL data changed timestamp");
    // 150 元素一包，12800 元素的 HOM/CDL 分界落在包内。
    for (int offset = 0; offset < HfnlConfig::allSpecByte; offset += 1200)
    {
        const int size = std::min(1200, HfnlConfig::allSpecByte - offset);
        const bool full = c->feed(QByteArray::fromRawData(bytes + offset, size), sampleTime + std::chrono::milliseconds(offset));
        require(full == (offset + size == HfnlConfig::allSpecByte), "HOM/CDL completed at wrong boundary");
        if (!full) require(c->constFrame().hom.isEmpty() && c->constFrame().cdl.isEmpty(), "partial HOM/CDL frame escaped");
        if (offset == 0) {
            c->feed(QByteArray(7, '\0'), sampleTime);
            c->feed(QByteArray(HfnlConfig::allSpecByte, '\0'), sampleTime); // 超过剩余容量，不能部分写入。
        }
    }
    require(c->constFrame().hom == expected.hom && c->constFrame().cdl == expected.cdl, "HOM/CDL decode, sign, endian or channel boundary changed");
    require(c->frameTime() == sampleTime, "HOM/CDL did not retain first accepted timestamp");
    const auto shared = c->constFrame();
    require(shared.hom.constData() == c->constFrame().hom.constData()
        && shared.cdl.constData() == c->constFrame().cdl.constData(), "HOM/CDL value copy was not shared");
    auto detached = shared;
    detached.hom[0] = -1; detached.cdl[0] = -1;
    require(c->constFrame().hom == expected.hom && c->constFrame().cdl == expected.cdl, "consumer mutation altered original HOM/CDL frame");
    c->feed(QByteArray(HfnlConfig::allSpecByte, '\0'), sampleTime);
    require(c->constFrame().hom == expected.hom, "completed HOM/CDL frame was overwritten");
    auto retry = c->makeSelf();
    require(!retry->settled() && retry->constFrame().hom.isEmpty() && retry->frameTime() == RxTime{}
        && retry->context().sessionDir == context.sessionDir && retry->timeoutMs() == c->timeoutMs(), "HOM/CDL retry retained data or lost context");
    retry->feed(QByteArray(HfnlConfig::allSpecByte, '\0'), sampleTime);
    require(retry->constFrame().hom[0] == 0 && c->constFrame().hom[0] == expected.hom[0]
        && retry->constFrame().hom.constData() != c->constFrame().hom.constData()
        && retry->constFrame().cdl.constData() != c->constFrame().cdl.constData()
        && !proto->settled() && proto->constFrame().hom.isEmpty() && proto->frameTime() == RxTime{},
        "HOM/CDL retry reused writable storage or mutated prototype");
    c.reset();
    require(shared.hom == expected.hom && shared.cdl == expected.cdl, "HOM/CDL shared data did not outlive collector");
}

template<LidarQGeometry geo>
void lidarQData()
{
    const auto makePacket = [](int index, quint16 id) {
        QByteArray packet(geo.packetSize, '\0');
        std::memcpy(packet.data(), LidarQConfig::HeaderSign, 4);
        qToBigEndian(id, packet.data() + 4);
        qToBigEndian(static_cast<quint16>(index), packet.data() + 6);
        constexpr int n = geo.bytesPerPacket() / 2;
        for (int i = 0; i < n; ++i) {
            const auto value = static_cast<quint16>((index - 1) * n + i);
            qToUnaligned(value, packet.data() + 8 + i * 2);
        }
        return packet;
    };
    const auto proto = LidarQCollector<geo>::createPrototype(LidarQConfig::AccumSecDefault, DAQContext{{}, {}, "Q", false});
    auto c = proto->makeSelf();
    auto invalid = makePacket(1, 1); invalid[0] = 'X';
    c->feed(invalid, sampleTime);
    c->feed(makePacket(0, 1), sampleTime); c->feed(makePacket(geo.packetsPerFrame() + 1, 1), sampleTime);
    c->feed(QByteArray(geo.packetSize - 1, '\0'), sampleTime);
    c->feed(QByteArray(geo.packetSize + 1, '\0'), sampleTime);
    require(!c->settled() && c->constFrame().isEmpty() && c->frameTime() == RxTime{}, "invalid LidarQ packet changed state");
    c->feed(makePacket(1, 1), sampleTime); // 旧帧未收完；新帧替换，倒序收包。
    QVector<double> expected(geo.row * geo.col);
    for (int i = 0; i < expected.size(); ++i) expected[i] = static_cast<quint16>(i);
    for (int index = geo.packetsPerFrame(); index >= 1; --index) {
        const QByteArray storage = QByteArray(1, '\0') + makePacket(index, 2);
        const bool full = c->feed(QByteArray::fromRawData(storage.constData() + 1, geo.packetSize), sampleTime + std::chrono::seconds(1));
        require(full == (index == 1), "LidarQ frame replacement or packet count changed");
        if (!full) require(c->constFrame().isEmpty(), "partial LidarQ frame escaped");
    }
    require(c->constFrame() == expected && c->frameTime() == (sampleTime + std::chrono::seconds(1)), "LidarQ packet placement, host endian or packet-one time changed");
    const auto shared = c->constFrame();
    require(shared.constData() == c->constFrame().constData(), "LidarQ copy was not shared");
    auto copy = shared; copy[0] = -1;
    c->feed(makePacket(1, 3), sampleTime);
    require(c->constFrame() == expected, "completed LidarQ spectrum changed");
    const auto retry = c->makeSelf();
    require(retry->constFrame().isEmpty() && retry->frameTime() == RxTime{} && retry->context().sessionDir == "Q", "LidarQ retry not fresh");
    for (int index = 1; index <= geo.packetsPerFrame(); ++index) {
        auto packet = makePacket(index, 3);
        std::memset(packet.data() + LidarQConfig::HeaderSize, 0, geo.bytesPerPacket());
        retry->feed(packet, sampleTime);
    }
    require(retry->settled() && retry->constFrame().first() == 0 && c->constFrame() == expected
        && retry->constFrame().constData() != c->constFrame().constData()
        && !proto->settled() && proto->frameTime() == RxTime{} && proto->constFrame().isEmpty(),
        "LidarQ attempts shared writable storage or modified prototype");
    c.reset(); require(shared == expected, "shared LidarQ spectrum expired");
}

void simData()
{
    const auto proto = SimCardCollector::createPrototype(1);
    auto c = proto->makeSelf();
    c->feed(QByteArray(SimCardWire::headerBytes + SimCardConfig::frameBytes - 1, '\0'), sampleTime);
    c->feed(QByteArray(SimCardWire::headerBytes + SimCardConfig::frameBytes + 1, '\0'), sampleTime);
    require(!c->settled() && c->constFrame().isEmpty() && c->frameTime() == RxTime{}, "invalid SIM length changed state");
    QByteArray storage(SimCardWire::headerBytes + SimCardConfig::frameBytes + 1, '\0');
    const auto command = SimCardWire::decode<SimCardWire::Command>(c->buildStart().first());
    qToUnaligned(command->requestId, storage.data() + 1);
    QVector<double> expected(SimCardConfig::frameBytes / 2);
    for (qsizetype i = 0; i < expected.size(); ++i) {
        const auto word = static_cast<quint16>(65535 - i % 65536);
        qToUnaligned(word, storage.data() + 1 + SimCardWire::headerBytes + i * 2);
        expected[i] = word;
    }
    require(c->feed(QByteArray::fromRawData(storage.constData() + 1, SimCardWire::headerBytes + SimCardConfig::frameBytes), sampleTime), "valid SIM frame rejected");
    require(c->constFrame() == expected && c->frameTime() == sampleTime, "SIM widened values or timestamp changed");
    const auto shared = c->constFrame();
    require(shared.constData() == c->constFrame().constData(), "SIM copy was not shared");
    auto copy = shared; copy[0] = -1;
    c->feed(QByteArray(SimCardConfig::frameBytes, '\0'), sampleTime);
    require(c->constFrame() == expected, "completed SIM frame changed");
    auto retry = c->makeSelf();
    require(!retry->feed(QByteArray::fromRawData(storage.constData() + 1, storage.size() - 1), sampleTime)
            && retry->constFrame().isEmpty(), "SIM retry accepted an old request result");
    const auto retryCommand = SimCardWire::decode<SimCardWire::Command>(retry->buildStart().first());
    QByteArray retryFrame(SimCardWire::headerBytes + SimCardConfig::frameBytes, '\0');
    qToUnaligned(retryCommand->requestId, retryFrame.data());
    require(retry->feed(retryFrame, sampleTime) && retry->constFrame().first() == 0
        && c->constFrame() == expected && retry->constFrame().constData() != c->constFrame().constData()
        && !proto->settled() && proto->constFrame().isEmpty() && proto->frameTime() == RxTime{},
        "SIM attempts shared writable storage or modified prototype");
}
}

void acquisitionCommands()
{
    const DAQContext context{{}, {}, "parameter-snapshot", false};
    for (const int seconds : {std::numeric_limits<int>::min(), 0, 1, 0x1234, std::numeric_limits<int>::max()})
    {
        const auto h = HfnlCollector::createPrototype(seconds, context);
        require(h->timeoutMs() == (std::clamp(seconds, HfnlConfig::accumMin, HfnlConfig::accumMax) + 2) * 1000,
                "HOM/CDL timeout did not clamp before arithmetic");
        require(h->buildStart() == HfnlCollector::createPrototype(1)->buildStart() && h->makeSelf()->timeoutMs() == h->timeoutMs(),
                "HOM/CDL protocol or retry parameters changed");
        const auto sim = SimCardCollector::createPrototype(seconds, context);
        const auto command = SimCardWire::decode<SimCardWire::Command>(sim->buildStart().first());
        const auto retry = sim->makeSelf();
        const auto retried = SimCardWire::decode<SimCardWire::Command>(retry->buildStart().first());
        require(command && retried && command->accumSec == std::clamp(seconds, SimCardConfig::AccumSecMin, SimCardConfig::AccumSecMax)
                && retried->accumSec == command->accumSec && sim->timeoutMs() == command->accumSec * 1000 + 2000
                && retry->timeoutMs() == sim->timeoutMs() && command->requestId != retried->requestId
                && retry->context().sessionDir == context.sessionDir, "SIM parameter bounds or retry identity changed");
        const auto q450 = LidarQ450x200Collector::createPrototype(seconds, context);
        const auto q640 = LidarQ640x128Collector::createPrototype(seconds, context);
        const auto bytes = q450->buildStart().first();
        require(bytes.size() == 4 && bytes.left(2) == QByteArray::fromHex("aa01")
                && qFromBigEndian<quint16>(bytes.constData() + 2) == std::clamp(seconds, 1, 65535)
                && q640->buildStart() == q450->buildStart() && q450->makeSelf()->buildStart() == q450->buildStart()
                && q640->makeSelf()->context().sessionDir == context.sessionDir,
                "LidarQ acquisition command bounds, endian or retry parameters changed");
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--gmb-dwell")))
    {
        gmbDwell();
        return 0;
    }
    acquisitionCommands();
    gmbFactories<SqafCollector>(); gmbFactories<McztCollector>(); gmbFactories<SimGimbalCollector>();
    hfnlData(); lidarQData<LidarQGeometry::Geo450x200>(); lidarQData<LidarQGeometry::Geo640x128>(); simData();
    qInfo("PASS: typed constFrame, HOM/CDL signed/endian/channel boundary, two LidarQ geometries/reordered/replaced packets, SIM, invalid lengths, timestamps, completed immutability, retry and COW lifetime");
    qInfo("PASS: seven read-only prototype factories, inaccessible constructors, independent writable attempts and fresh retry configuration");
}
