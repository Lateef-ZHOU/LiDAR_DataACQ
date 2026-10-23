#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>
#include <QByteArray>
#include <QEventLoop>
#include <QMetaObject>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QtEndian>

#include "Algorithm/Geometry/GimbalModel.h"
#include "Algorithm/Sim/LidarForward.h"
#include "Device/Base/HandleBase.h"

// 虚拟线协议只在 Collector 与 Handle 之间。请求号随命令和结果走，旧合成结果不能喂进新斗。
namespace SimCardWire
{
    struct Command
    {
        enum Kind : int { Accumulate, Stop };
        Kind kind;
        int accumSec;
        quint64 requestId;
    };
    static_assert(std::is_trivially_copyable_v<Command>);
    inline constexpr qsizetype headerBytes = sizeof(quint64);

    template <typename T>
    [[nodiscard]] inline QByteArray encode(const T &v)
    { return QByteArray(reinterpret_cast<const char *>(&v), sizeof v); }

    template <typename T>
    [[nodiscard]] inline std::optional<T> decode(const QByteArray &b)
    {
        if (b.size() != static_cast<qsizetype>(sizeof(T))) return std::nullopt;
        T v;
        std::memcpy(&v, b.constData(), sizeof v);
        return v;
    }
}

struct SimSceneSettings
{
    LidarForward::Detector detector;
    double penaltyDb;
    int framesPerSec;
    unsigned seed;
};
struct SimSceneStamp
{
    VerticalWindProfilePtr profile; // 时间使用帧本身的 RxTime，不混用风场演化的单调钟。
    SimSceneSettings settings;
};
struct SimSamplingInput
{
    WorldPoseHistory poses;
    std::vector<SimSceneStamp> scenes;
};
Q_DECLARE_METATYPE(SimSamplingInput)

// 查询只在主线程调用。工作线程收到的是完整输入，不访问设备、QML 或这些查询函数。
struct SimCardParams
{
    QString mount;
    std::function<SimSamplingInput(RxTime begin, RxTime end)> sample;
    [[nodiscard]] bool operator==(const SimCardParams &o) const { return mount == o.mount; }
};

// 连接对象属于 Handle 工作线程；只有只读连接参数允许主线程借用。
class SimCardConn final : public QObject
{
public:
    explicit SimCardConn(const SimCardParams &p) : params(p) {}
    const SimCardParams params;
    void run() { loop_.exec(); }
    void quit() { loop_.quit(); }

    // [工作线程] 风场与指向都按前值保持，按二者变化点分段累积。
    // 帧数累计后再取整，避免高频角度回报把每段都舍成零。
    [[nodiscard]] QByteArray synthesize(const quint64 requestId, const RxTime begin, const RxTime end,
                                       const SimSamplingInput &input)
    {
        const auto &poses = input.poses;
        const auto &scenes = input.scenes;
        if (end <= begin || poses.empty() || scenes.empty() || poses.front().first > begin
            || !scenes.front().profile || scenes.front().profile->at > begin) return {};
        for (std::size_t i = 0; i < poses.size(); ++i)
            if ((i && poses[i].first < poses[i - 1].first)
                || !std::isfinite(poses[i].second.azimuth()) || !std::isfinite(poses[i].second.elevation())) return {};
        for (std::size_t i = 0; i < scenes.size(); ++i)
            if (!scenes[i].profile || !scenes[i].profile->hasValidGrid() || scenes[i].settings.framesPerSec <= 0
                || (i && scenes[i].profile->at < scenes[i - 1].profile->at)) return {};

        const auto seed = scenes.back().settings.seed;
        if (!seeded_ || *seeded_ != seed) { rng_.seed(seed); seeded_ = seed; }
        std::vector<std::uint64_t> sum;
        std::size_t poseIndex = 0, sceneIndex = 0;
        double frameCount = 0.0;
        auto from = begin;
        while (from < end) {
            while (poseIndex + 1 < poses.size() && poses[poseIndex + 1].first <= from) ++poseIndex;
            while (sceneIndex + 1 < scenes.size() && scenes[sceneIndex + 1].profile->at <= from) ++sceneIndex;
            auto to = end;
            if (poseIndex + 1 < poses.size()) to = std::min(to, poses[poseIndex + 1].first);
            if (sceneIndex + 1 < scenes.size()) to = std::min(to, scenes[sceneIndex + 1].profile->at);
            const auto &scene = scenes[sceneIndex];
            const auto previousFrames = std::llround(frameCount);
            frameCount += std::chrono::duration<double>(to - from).count() * scene.settings.framesPerSec;
            const auto frames = std::llround(frameCount) - previousFrames;
            if (frames > std::numeric_limits<int>::max()) return {};
            if (frames > 0) {
                auto detector = scene.settings.detector;
                detector.accumFrames = static_cast<int>(frames);
                detector.maxCounts = 1e12;
                const auto part = LidarForward::synthesize(detector, scene.settings.penaltyDb,
                                                          *scene.profile, poses[poseIndex].second, rng_);
                if (sum.empty()) sum = part;
                else {
                    if (part.size() != sum.size()) return {};
                    for (std::size_t k = 0; k < sum.size(); ++k) sum[k] += part[k];
                }
            }
            from = to;
        }
        if (sum.empty()) return {};
        const auto cap = static_cast<std::uint64_t>(scenes.back().settings.detector.maxCounts);
        QByteArray frame(SimCardWire::headerBytes + static_cast<qsizetype>(sum.size() * sizeof(quint16)), Qt::Uninitialized);
        qToUnaligned(requestId, frame.data());
        for (std::size_t i = 0; i < sum.size(); ++i)
            qToUnaligned(static_cast<quint16>(std::min<std::uint64_t>(std::min(sum[i], cap), 65535)),
                         frame.data() + SimCardWire::headerBytes + i * sizeof(quint16));
        return frame;
    }
private:
    QEventLoop loop_;
    std::mt19937 rng_;
    std::optional<unsigned> seeded_;
};

// 主线程接收命令、确定固定窗口并计时，到点同步取数后异步交给连接对象合成。
// 缺数据不产帧；既有 Device 看门狗负责重试。后台永不等待主线程，因此 stop/wait 无取数互等。
class SimCardHandle final : public Handle<SimCardParams, SimCardConn>
{
    Q_OBJECT
public:
    explicit SimCardHandle(DataCallback onData) : Handle(std::move(onData))
    {
        due_.setSingleShot(true);
        due_.setTimerType(Qt::PreciseTimer);
        QObject::connect(&due_, &QTimer::timeout, this, &SimCardHandle::capture);
    }
    ~SimCardHandle() override { due_.stop(); pending_.reset(); stop(); }
Q_SIGNALS:
    void connectionChanged(bool connected) override;
    void logMessage(const QString &text) const final;
private:
    Q_SIGNAL void synthesisRequested(quint64 requestId, RxTime begin, RxTime end, SimSamplingInput input);

    struct Pending
    {
        std::weak_ptr<SimCardConn> connection;
        quint64 requestId;
        RxTime begin;
        RxTime end;
    };
    // const 来自 Handle 的发送契约；这两个成员只在主线程读写。
    mutable QTimer due_;
    mutable std::optional<Pending> pending_;

    void capture()
    {
        const auto pending = std::exchange(pending_, std::nullopt);
        if (!pending) return;
        const auto connection = pending->connection.lock();
        if (!connection || !connection->params.sample) return;
        auto input = connection->params.sample(pending->begin, pending->end);
        if (input.poses.empty() || input.scenes.empty()) return;
        Q_EMIT synthesisRequested(pending->requestId, pending->begin, pending->end, std::move(input));
    }

    [[nodiscard]] std::shared_ptr<SimCardConn> connOpen(const SimCardParams &params) override
    { return std::make_shared<SimCardConn>(params); }

    [[nodiscard]] bool connLoop(std::shared_ptr<SimCardConn> connection, Sink sink) override
    {
        QObject::connect(this, &SimCardHandle::synthesisRequested, connection.get(),
            [weak = std::weak_ptr(connection), sink = std::move(sink)]
            (quint64 requestId, RxTime begin, RxTime end, const SimSamplingInput &input) {
                if (const auto c = weak.lock()) {
                    const auto frame = c->synthesize(requestId, begin, end, input);
                    if (!frame.isEmpty()) sink(c, frame, end);
                }
            }, Qt::QueuedConnection);
        connection->run();
        return true;
    }

    void connBreak(std::shared_ptr<SimCardConn> connection) const final
    {
        Q_ASSERT(QThread::currentThread() == thread());
        due_.stop();
        pending_.reset();
        if (connection) QMetaObject::invokeMethod(connection.get(), &SimCardConn::quit, Qt::QueuedConnection);
    }

    [[nodiscard]] bool connSend(std::shared_ptr<SimCardConn> connection, const QByteArray &data) const override
    {
        Q_ASSERT(QThread::currentThread() == thread());
        if (!connection) {
            Q_EMIT logMessage(QStringLiteral("设备未连接，无法发送数据"));
            return false;
        }
        const auto command = SimCardWire::decode<SimCardWire::Command>(data);
        if (!command) return false;
        if (command->kind == SimCardWire::Command::Stop) {
            if (pending_ && pending_->requestId == command->requestId) {
                due_.stop();
                pending_.reset();
            }
        } else if (command->kind == SimCardWire::Command::Accumulate && command->accumSec > 0
                   && command->accumSec <= std::numeric_limits<int>::max() / 1000) {
            const auto begin = std::chrono::system_clock::now();
            pending_ = Pending{connection, command->requestId, begin, begin + std::chrono::seconds(command->accumSec)};
            due_.start(command->accumSec * 1000);
        } else return false;
        return true;
    }

    [[nodiscard]] RXRuling onRX(const QByteArray &raw, const RxTime at, std::shared_ptr<SimCardConn>) override
    { return {RXRuling::Decode, raw, at}; }
    [[nodiscard]] TXRuling onTX(const QByteArray &payload, std::shared_ptr<SimCardConn>) const override
    { return {TXRuling::Encode, payload}; }
};
