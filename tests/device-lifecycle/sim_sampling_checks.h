#include <vector>
#pragma once
#include <QSemaphore>
#include "DAQFamily/DAQFrames.h"
#include <algorithm>
#include <initializer_list>
#include <optional>
#include <QSignalSpy>


// 将既有 Qt 测试命令转换为自有字节。
static std::vector<unsigned char> samplingSendBytes(const QByteArray &bytes)
{
    return {reinterpret_cast<const unsigned char *>(bytes.constData()),
            reinterpret_cast<const unsigned char *>(bytes.constData()) + bytes.size()};
}

// 固定输入便于验证线程与窗口；沿真实 Handle/合成器/Collector 接口，不替换取数机制。
using SceneFrame = WindProfileFrame<SimCardRange>;
static std::shared_ptr<const SceneFrame> sceneFrame(RxTime at,
    std::initializer_list<std::optional<LinAlg::ColumnVector<3>>> values, double elevation = 90)
{
    auto result = std::make_shared<SceneFrame>(at, elevation);
    if (values.size()) {
        result->fill(*(values.end() - 1));
        std::copy(values.begin(), values.end(), result->begin());
    }
    return result;
}

inline SimSamplingInput samplingInput(RxTime begin)
{
    LidarForward::Detector detector{2, 16, 0, 60, 1, -8, 10, 0.2, 500, 2, 1, 0, 65535};
    auto profile = sceneFrame(begin, {LinAlg::ColumnVector<3>{5, 0, 0}, LinAlg::ColumnVector<3>{5, 0, 0}});
    return {std::make_shared<const WorldPoseHistory>(WorldPoseHistory{{begin, WorldModel(0, 0)}}), {{profile, {detector, 0, 10, 7}}}};
}

inline void angleHistorySampling()
{
    AngleChartItem chart({{"capacity", 550}, {"intervalSeconds", 0.02}});
    const RxTime begin{std::chrono::duration_cast<RxTime::duration>(std::chrono::nanoseconds{1700000000123456700LL})};
    chart.append(begin, 0, 0, 359, 10);
    chart.append(begin + std::chrono::milliseconds(20), 0, 0, 359, 10);
    chart.append(begin + std::chrono::milliseconds(40), 0, 0, 1, 20);
    chart.append(begin + std::chrono::milliseconds(80), 0, 0, 90, 30);
    const auto history = chart.worldHistory(begin, begin + std::chrono::milliseconds(60));
    require(history && history->size() == 2 && history->front().first == begin
            && history->back().second.azimuth() == 1, "angle history lost time precision, direction or fixed end");
    require(!chart.worldHistory(begin - std::chrono::seconds(1), begin - std::chrono::milliseconds(1)), "disjoint angle window was extrapolated");
    chart.append(begin + std::chrono::seconds(1), 0, 0, std::numeric_limits<double>::quiet_NaN(), 0);
    require(!chart.worldHistory(begin, begin + std::chrono::seconds(2)), "invalid angle interval was accepted");
    require(SimGimbalDevice::staticMetaObject.indexOfProperty("angleHistory") < 0
            && SqafDevice::staticMetaObject.indexOfProperty("angleHistory") < 0
            && McztDevice::staticMetaObject.indexOfProperty("angleHistory") < 0,
            "gimbal backend still exposes chart registration");
    qInfo("PASS: exact angle-history timestamps, fixed window, repeated directions, missing/invalid data and no backend chart property");
}

inline void synthesisHistory()
{
    const auto begin = std::chrono::system_clock::now();
    const auto end = begin + std::chrono::seconds(1);
    const auto stationary = samplingInput(begin);
    auto moving = stationary;
    auto movingPoses = std::make_shared<WorldPoseHistory>(*stationary.poses);
    movingPoses->emplace_back(begin + std::chrono::milliseconds(500), WorldModel(90, 0));
    moving.poses = std::move(movingPoses);
    SimSpectrumGenerator reference, changed, dense, missing;
    const auto base = reference.synthesize(1, begin, end, stationary);
    require(!base.isEmpty() && changed.synthesize(1, begin, end, moving) != base,
            "synthesis ignored angle history within the accumulation window");
    auto frequent = stationary;
    auto frequentPoses = std::make_shared<WorldPoseHistory>(*stationary.poses);
    for (int i = 1; i < 100; ++i)
        frequentPoses->emplace_back(begin + std::chrono::milliseconds(10 * i), WorldModel(i % 2, 0));
    frequent.poses = std::move(frequentPoses);
    require(!dense.synthesize(1, begin, end, frequent).isEmpty(), "high-frequency angles rounded every subinterval to zero");
    require(missing.synthesize(1, begin, end, {}).isEmpty(), "missing history produced a spectrum");
    auto varying = stationary;
    auto changedProfile = sceneFrame(begin + std::chrono::milliseconds(500), {LinAlg::ColumnVector<3>{0, 5, 0}, LinAlg::ColumnVector<3>{0, 5, 0}});
    varying.scenes.push_back({changedProfile, stationary.scenes.front().settings});
    SimSpectrumGenerator fieldChange;
    require(fieldChange.synthesize(1, begin, end, varying) != base, "synthesis ignored wind history");
    SimSpectrumGenerator sequenceA, sequenceB;
    for (quint64 request = 1; request <= 5; ++request)
        require(sequenceA.synthesize(request, begin, end, moving) == sequenceB.synthesize(request, begin, end, moving),
                "equal connection histories did not reproduce the random sequence");
    require(sequenceA.synthesize(6, begin, end, {}).isEmpty(), "missing input produced output");
    require(sequenceA.synthesize(7, begin, end, moving) == sequenceB.synthesize(7, begin, end, moving),
            "missing input advanced random state");
    auto newSeed = moving;
    newSeed.scenes.back().settings.seed = 123;
    SimSpectrumGenerator freshSeed;
    require(sequenceA.synthesize(8, begin, end, newSeed) == freshSeed.synthesize(8, begin, end, newSeed),
            "changing seed did not reset the sequence");
    SimSpectrumGenerator reconnected;
    require(reconnected.synthesize(1, begin, end, stationary) == base, "new connection did not restart random state");
    qInfo("PASS: time-varying angle/wind integration, fractional frame accumulation and missing input");
}

inline void mainThreadSampling()
{
    auto *const gui = QThread::currentThread();
    std::atomic<int> frames = 0;
    std::atomic<bool> workerDelivery = false;
    int queries = 0;
    RxTime queriedBegin{}, queriedEnd{}, receivedAt{};
    quint64 receivedId = 0;
    CallbackHandle<LidarSimCardHandle> handle([&](const QByteArray &data, RxTime at) {
        workerDelivery = QThread::currentThread() != gui;
        receivedAt = at;
        receivedId = qFromUnaligned<quint64>(data.constData());
        ++frames;
    });
    SimCardParams<SimSpectrumGenerator::Input> params;
    params.sourceKey = &params;
    params.capture = [&](RxTime begin, RxTime end) {
        require(QThread::currentThread() == gui, "history queried outside GUI thread");
        ++queries; queriedBegin = begin; queriedEnd = end;
        return samplingInput(begin);
    };
    require(handle.open(params) && spinUntil([&] { return handle.isOpen(); }), "sampling handle did not open");
    QSignalSpy requests(&handle, &LidarSimCardHandle::logMessage);
    const auto commandAt = std::chrono::system_clock::now();
    require(handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Accumulate, 1, 1}))), "timer start failed");
    QThread::msleep(1150); // 明确阻塞 GUI，验证工作线程不来取数据，窗口也不随迟到回调滑动。
    require(queries == 0 && frames == 0, "accumulation timer still runs on worker");
    require(spinUntil([&] { return frames == 1; }), "delayed GUI did not resume sampling");
    require(workerDelivery && queries == 1 && queriedBegin >= commandAt
            && queriedEnd - queriedBegin == std::chrono::seconds(1)
            && queriedEnd < std::chrono::system_clock::now() && receivedAt == queriedEnd && receivedId == 1,
            "window shifted at capture or computation ran on GUI");
    require(handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Accumulate, 1, 2})))
            && handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Stop, 0, 2}))), "cancel command failed");
    QThread::msleep(1050); QCoreApplication::processEvents();
    require(queries == 1 && frames == 1, "canceled timer still queried history");
    require(handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Accumulate, 1, 3})))
            && handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Accumulate, 1, 4})))
            && handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Stop, 0, 3}))), "replacement failed");
    require(spinUntil([&] { return frames == 2; }) && receivedId == 4 && queries == 2,
            "old stop canceled the replacement or old timer survived");
    handle.close();
    params.capture = [&](RxTime, RxTime) { ++queries; return std::optional<SimSamplingInput>{}; };
    require(handle.open(params) && spinUntil([&] { return handle.isOpen(); }), "sampling reconnect failed");
    const int logsBefore = requests.size();
    require(handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Accumulate, 1, 5}))), "empty sampling start failed");
    require(spinUntil([&] { return queries == 3; }), "empty sampling not called");
    require(frames == 2 && requests.size() == logsBefore, "missing input uploaded data or logged a sampling error");
    require(handle.send(samplingSendBytes(SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Accumulate, 1, 6}))), "pending-stop start failed");
    handle.close();
    QThread::msleep(1050); QCoreApplication::processEvents();
    require(queries == 3, "stopped handle retained GUI timer");
    qInfo("PASS: GUI timer/query, fixed delayed window, worker-only delivery, cancel/replacement, silent empty input and disconnect");
}

inline void samplingShutdownAndStaleFrame()
{
    QSemaphore entered, release, completed;
    struct Key : DAQParamsKey { Key() {} };
    const SimCardCollector prototype(Key{}, 1);
    auto active = prototype.makeSelf();
    std::atomic<std::shared_ptr<SimCardCollector>> receiving(active);
    std::atomic<bool> accepted = false;
    int queries = 0;
    auto handle = std::make_unique<CallbackHandle<LidarSimCardHandle>>([&](const QByteArray &data, RxTime at) {
        entered.release(); acquire(release);
        accepted = receiving.load()->feed(
            {reinterpret_cast<const unsigned char *>(data.constData()), static_cast<std::size_t>(data.size())}, at);
        completed.release();
    });
    SimCardParams<SimSpectrumGenerator::Input> params;
    params.sourceKey = &params;
    params.capture = [&](RxTime begin, RxTime) {
        ++queries;
        auto input = samplingInput(begin);
        input.scenes.front().settings.detector.rows = SimCardConfig::geometry.row;
        input.scenes.front().settings.detector.cols = SimCardConfig::geometry.col;
        return input;
    };
    require(handle->open(params) && spinUntil([&] { return handle->isOpen(); }), "shutdown handle did not open");
    const auto start = active->buildStart();
    require(start.size() == 1 && handle->send(start.front()), "shutdown acquisition did not start");
    require(spinUntil([&] { return entered.available() > 0; }), "worker did not reach delivery barrier");
    // 旧结果已经算好但尚未喂斗，主线程取消并开始新一轮；旧结果随后必须被新斗拒绝。
    const std::shared_ptr<const DAQCollector> running = active;
    const auto stop = running->buildStop();
    require(stop.size() == 1, "expected one instance-specific acquisition stop");
    const auto decodeCommand = [](const std::vector<unsigned char> &bytes) {
        const auto raw = QByteArray::fromRawData(reinterpret_cast<const char *>(bytes.data()), qsizetype(bytes.size()));
        return SimCardWire::decode<SimCardWire::Command>(raw);
    };
    const auto started = decodeCommand(start.front());
    const auto stopped = decodeCommand(stop.front());
    require(started && stopped && stopped->kind == SimCardWire::Command::Stop && stopped->requestId == started->requestId,
            "DAQ stop did not preserve the active request ID");
    require(handle->send(stop.front()), "in-flight cancel failed");
    auto retry = active->makeSelf(); receiving.store(retry);
    require(handle->send(retry->buildStart().front()), "in-flight retry failed");
    std::jthread unblock([&] { QThread::msleep(60); release.release(); });
    QElapsedTimer elapsed; elapsed.start();
    handle.reset(); // 主线程不泵事件；后台仅用已持有输入，退出不需要 GUI 回复。
    unblock.join(); acquire(completed);
    require(elapsed.elapsed() < 2000 && !accepted && !retry->settled() && queries == 1,
            "shutdown waited for GUI or stale result completed a replacement collector");
    QCoreApplication::processEvents();
    require(queries == 1, "late timer called a destroyed handle query");
    qInfo("PASS: main-thread destruction waits only for independent worker, old request result rejected after cancel/retry");
}
