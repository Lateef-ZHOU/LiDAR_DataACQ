#include "Device/DAQ/Sim/SimCardRunSide.h"
#include <QCoreApplication>
#include <limits>
#include <type_traits>
namespace {
void require(bool ok, const char *why) { if (!ok) qFatal("%s", why); }
template<class C> concept HasConstFrame = requires(const C &c) { c.constFrame(); };
static_assert(!HasConstFrame<DAQCollector>);
static_assert(std::same_as<decltype(std::declval<const SimCardCollector &>().constFrame()), const QVector<double> &>);
const RxTime sampleTime = RxTime(std::chrono::seconds(100000)) + std::chrono::microseconds(123456);
void simData()
{
    SimCardCollector c(1);
    c.feed(QByteArray(SimCardWire::headerBytes + SimCardConfig::frameBytes - 1, '\0'), sampleTime);
    c.feed(QByteArray(SimCardWire::headerBytes + SimCardConfig::frameBytes + 1, '\0'), sampleTime);
    require(!c.settled() && c.constFrame().isEmpty() && c.frameTime() == RxTime{}, "invalid SIM length changed state");
    QByteArray storage(SimCardWire::headerBytes + SimCardConfig::frameBytes + 1, '\0');
    const auto command = SimCardWire::decode<SimCardWire::Command>(c.buildStart().first());
    qToUnaligned(command->requestId, storage.data() + 1);
    QVector<double> expected(SimCardConfig::frameBytes / 2);
    for (qsizetype i = 0; i < expected.size(); ++i) {
        const auto word = static_cast<quint16>(65535 - i % 65536);
        qToUnaligned(word, storage.data() + 1 + SimCardWire::headerBytes + i * 2);
        expected[i] = word;
    }
    require(c.feed(QByteArray::fromRawData(storage.constData() + 1, SimCardWire::headerBytes + SimCardConfig::frameBytes), sampleTime), "valid SIM frame rejected");
    require(c.constFrame() == expected && c.frameTime() == sampleTime, "SIM widened values or timestamp changed");
    const auto shared = c.constFrame();
    require(shared.constData() == c.constFrame().constData(), "SIM copy was not shared");
    auto copy = shared; copy[0] = -1;
    c.feed(QByteArray(SimCardConfig::frameBytes, '\0'), sampleTime);
    require(c.constFrame() == expected, "completed SIM frame changed");
    auto retry = c.makeSelf();
    require(!retry->feed(QByteArray::fromRawData(storage.constData() + 1, storage.size() - 1), sampleTime)
            && retry->constFrame().isEmpty(), "SIM retry accepted an old request result");
}
}
void acquisitionCommands()
{
    const DAQContext context{{}, {}, "parameter-snapshot", false};
    for (const int seconds : {std::numeric_limits<int>::min(), 0, 1, 0x1234, std::numeric_limits<int>::max()})
    {
        SimCardCollector sim(seconds, context);
        const auto command = SimCardWire::decode<SimCardWire::Command>(sim.buildStart().first());
        const auto retry = sim.makeSelf();
        const auto retried = SimCardWire::decode<SimCardWire::Command>(retry->buildStart().first());
        require(command && retried && command->accumSec == std::clamp(seconds, SimCardConfig::AccumSecMin, SimCardConfig::AccumSecMax)
                && retried->accumSec == command->accumSec && sim.timeoutMs() == command->accumSec * 1000 + 2000
                && retry->timeoutMs() == sim.timeoutMs() && command->requestId != retried->requestId
                && retry->context().sessionDir == context.sessionDir, "SIM parameter bounds or retry identity changed");

    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    acquisitionCommands();
    simData();
    qInfo("PASS: SIM constFrame, values, timestamps, invalid lengths, retries and shared lifetime");
}
