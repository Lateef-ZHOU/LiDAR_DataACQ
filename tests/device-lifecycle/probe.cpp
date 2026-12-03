#include "ObjectPolicy.h"
#include <string>
#include "CallbackHandle.h"
#include "ChartTypes.h"
#include "DAQFamily/AcqSaver.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <coroutine>
#include <format>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <mutex>
#include <vector>
#include <QEvent>
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QElapsedTimer>
#include <QSemaphore>
#include <QProcess>
#include <QPointer>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <QThread>
#include <QQmlEngine>
#include <QQmlComponent>
#include "SqafDevice.h"
#include "McztDevice.h"
#include "SimGimbalDevice.h"
#include "HfnlDevice.h"
#include "LidarQDevice.h"
#include "SimCardDevice.h"
#include "AngleChartItem.h"
#include "FixedTask.h"
#include "CycleTask.h"
#include "SnakeTask.h"


// 将既有 Qt 测试命令转换为自有字节。
static std::vector<unsigned char> sendBytes(const QByteArray &bytes)
{
    return {reinterpret_cast<const unsigned char *>(bytes.constData()),
            reinterpret_cast<const unsigned char *>(bytes.constData()) + bytes.size()};
}

// 仅测试的具体型号夹具；生产设备清单在 Workbench.qml，后端归各自页面。
struct DeviceFixture : QObject
{
    SqafDevice sqaf{nullptr};
    McztDevice mczt{nullptr};
    SimGimbalDevice simGimbal{nullptr};
    HfnlDevice hfnl{nullptr};
    LidarQ450x200Device q450{nullptr};
    LidarQ640x128Device q640{nullptr};
    SimCardDevice sim{gimbals()};
    std::vector<std::reference_wrapper<GMBFamily>> gimbals() { return {sqaf, mczt, simGimbal}; }
    std::vector<std::reference_wrapper<DAQFamily>> cards() { return {hfnl, q450, q640, sim}; }
};

// 用确定性屏障卡住回调，避免靠睡眠碰运气重现退出竞态。
void require(bool ok, const char *message)
{
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); qFatal("%s", message); }
}

// 与任务页一样，仅消费信号携带的快照；首次通知前为空闲。
struct ObservedRun final : QObject
{
    explicit ObservedRun(TaskBase &task)
    {
        connect(&task, &TaskBase::runChanged, this, [this](TaskRunState state) { latest = std::move(state); });
    }
    TaskRunState latest;
};

void acquire(QSemaphore &semaphore)
{
    require(semaphore.tryAcquire(1, 5000), "barrier timed out");
}

struct ProbeState
{
    QSemaphore opening, allowOpen, entered, allowCallback, breaking, allowLoop, loopExited;
    std::atomic<int> active = 0, callbacks = 0, cleanups = 0, membersDestroyed = 0;
    QSemaphore allowData, afterData, loopEntered;
    std::atomic<int> starts = 0, stops = 0;
    bool waitData = false;
    bool repeatData = false;
    QByteArray payload{"frame"};
    RxTime at{};
    bool delayOpen = false;
    bool reconnect = false;
    bool sendSucceeds = true;
    std::vector<std::vector<unsigned char>> written; // 所属线程的实际发送尝试。
};

struct ProbeParams
{
    std::shared_ptr<ProbeState> state;
    bool operator==(const ProbeParams &) const = default;
};

struct ProbeConn { std::shared_ptr<ProbeState> state; };

class ProbeHandle : public Handle<ProbeParams, ProbeConn>
{
    Q_OBJECT
public:
    using Handle::Handle;
    ~ProbeHandle() override = default;
Q_SIGNALS:
    void enteringTransportCleanup();
    void connectionChanged(HandleCore::ResourcePhase) override;
    void logMessage(const std::string &text) const final;
protected:
    void PreDestruction() noexcept override
    {
        static_assert(LifecycleLayer<ProbeHandle, decltype(&ProbeHandle::PreDestruction), HandleBase>);
        Q_EMIT enteringTransportCleanup();
        Handle::PreDestruction();
    }
private:
    std::shared_ptr<ProbeConn> connOpen(const ProbeParams &params) override
    {
        opening_.store(params.state);
        params.state->opening.release();
        if (params.state->delayOpen) acquire(params.state->allowOpen);
        return std::make_shared<ProbeConn>(params.state);
    }
    bool connLoop(std::shared_ptr<ProbeConn> conn,
        std::function<void(std::shared_ptr<ProbeConn>, std::span<const unsigned char>, RxTime)> sink) override
    {
        const auto state = conn->state;
        state->loopEntered.release(); // 实际 Handle 已发布连接并发出 true；不要求 GUI 泵事件。
        do
        {
            if (state->waitData) acquire(state->allowData);
            if (state->repeatData && state->breaking.available() != 0) break;
            sink(conn, {reinterpret_cast<const unsigned char *>(state->payload.constData()), static_cast<std::size_t>(state->payload.size())}, state->at);
            state->afterData.release();
            if (state->reconnect)
            {
                state->loopExited.release();
                return false;
            }
        }
        while (state->repeatData);
        acquire(state->allowLoop);
        return true;
    }
    void connBreak(std::shared_ptr<ProbeConn>) const final
    {
        if (auto state = opening_.load())
        {
            state->breaking.release();
            state->allowLoop.release();
            state->allowData.release();
        }
    }
    bool connSend(std::shared_ptr<ProbeConn> conn, const std::vector<unsigned char> &view) const override
    {
        const auto bytes = QByteArray::fromRawData(reinterpret_cast<const char *>(view.data()), static_cast<qsizetype>(view.size()));
        if (!conn)
        {
            Q_EMIT logMessage("设备未连接，无法发送数据");
            return false;
        }
        conn->state->written.push_back(view);
        if (bytes == "start") ++conn->state->starts;
        if (bytes == "stop") ++conn->state->stops;
        if (const auto command = SimCardWire::decode<SimCardWire::Command>(bytes);
            command && command->kind == SimCardWire::Command::Accumulate) {
            const auto payload = QByteArray(SimCardConfig::frameBytes, '\0');
            conn->state->payload = SimCardWire::encode(command->requestId) + payload;
        }
        if (const auto command = SimCardWire::decode<SimCardWire::Command>(bytes);
            command && command->kind == SimCardWire::Command::Stop)
            ++conn->state->stops;
        if (!conn->state->sendSucceeds)
        {
            Q_EMIT logMessage("测试传输发送失败");
            return false;
        }
        return true;
    }
    RXRuling onRX(std::span<const unsigned char> view, RxTime at, std::shared_ptr<ProbeConn>) override
    {
        return {view, RXRuling::Decode, at};
    }
    TXRuling onTX(const std::vector<unsigned char> &payload, std::shared_ptr<ProbeConn>) const override
    {
        return {{payload.begin(), payload.end()}, TXRuling::Encode};
    }
    std::atomic<std::shared_ptr<ProbeState>> opening_;
};

// 实际 Handle 重连机制配受控传输：不打开 Npcap、不访问硬件。
class PcapSnapshotHandle final : public Handle<PcapParams, PcapParams>
{
    Q_OBJECT
public:
    PcapSnapshotHandle() = default;
    ~PcapSnapshotHandle() override { PreDestruction(); }
    void loseConnection() { clean_.store(false); loop_.release(); }
    int opens() const { const std::lock_guard guard(gate_); return static_cast<int>(opened_.size()); }
    PcapParams snapshot(int i) const { const std::lock_guard guard(gate_); return opened_.at(i); }
Q_SIGNALS:
    void connectionChanged(HandleCore::ResourcePhase) override;
    void logMessage(const std::string &) const final;
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<PcapSnapshotHandle, decltype(&PcapSnapshotHandle::PreDestruction), HandleBase>);
        static_assert(!FinalLifecycleLayer<PcapSnapshotHandle, decltype(&PcapSnapshotHandle::PreDestruction),
                                           HandleBase, DeviceBase>);
        Handle::PreDestruction();
    }
    void onData(std::span<const unsigned char>, RxTime) override {}
    std::shared_ptr<PcapParams> connOpen(const PcapParams &params) override
    {
        const std::lock_guard guard(gate_);
        opened_.push_back(params);
        return std::make_shared<PcapParams>(params);
    }
    bool connLoop(std::shared_ptr<PcapParams>,
        std::function<void(std::shared_ptr<PcapParams>, std::span<const unsigned char>, RxTime)>) override
    {
        loop_.acquire();
        return clean_.exchange(true);
    }
    void connBreak(std::shared_ptr<PcapParams>) const override { clean_.store(true); loop_.release(); }
    bool connSend(std::shared_ptr<PcapParams>, const std::vector<unsigned char> &) const override { return true; }
    RXRuling onRX(std::span<const unsigned char>, RxTime, std::shared_ptr<PcapParams>) override { return {}; }
    TXRuling onTX(const std::vector<unsigned char> &, std::shared_ptr<PcapParams>) const override { return {}; }
    mutable QSemaphore loop_;
    mutable std::atomic<bool> clean_{true};
    mutable std::mutex gate_;
    std::vector<PcapParams> opened_;
};

// 探针请求：只带本次的停机命令表。
struct ProbeRequest { std::vector<std::vector<unsigned char>> stopCommands; };
class ProbeCollector final : public Collector<QByteArray>
{
public:
    ProbeCollector(const ProbeRequest &request = {}) : parameters(request) {}
    const ProbeRequest parameters;
    [[nodiscard]] std::shared_ptr<ProbeCollector> makeSelf() const
    {
        return std::make_shared<ProbeCollector>(parameters);
    }
    bool settled() const override { return false; }
    std::vector<std::vector<unsigned char>> buildStart() const override { return {}; }
    std::vector<std::vector<unsigned char>> buildStop() const { return parameters.stopCommands; }
    int timeoutMs() const override { return 0; }
private:
    void onFeed(const QByteArray &, RxTime) override {}
};

// 机制探针：收包钩子转给所属 ProbeDevice 交入的测试闭包，以观测回调与析构的先后。
class ProbeCore final : public Device<ProbeHandle, ProbeCollector>
{
    Q_OBJECT
public:
    using Stream = std::function<std::optional<QByteArray>(std::span<const unsigned char>, RxTime)>;
    ProbeCore(Stream stream, QObject *parent) : Device({}, {}, parent), stream_(std::move(stream)) {}
    ~ProbeCore() override { PreDestruction(); }
Q_SIGNALS:
    void lockChanged(HandleCore::ResourcePhase) override;
private:
    std::optional<QByteArray> onStream(std::span<const unsigned char> raw, RxTime at) override { return stream_(raw, at); }
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<ProbeCore, decltype(&ProbeCore::PreDestruction),
                                          HandleBase, DeviceBase>);
        Device::PreDestruction();
    }
    const Stream stream_;
};
static_assert(std::derived_from<ProbeCore, ProbeHandle>);
static_assert(!std::derived_from<DeviceBase, QObject>);
static_assert(!std::is_default_constructible_v<ProbeCore> && std::is_final_v<ProbeCore>);

class ProbeDevice final : public QObject
{
public:
    explicit ProbeDevice(std::shared_ptr<ProbeState> state)
        : state_(std::move(state)), sentinel_{state_},
          core_(new ProbeCore([this](std::span<const unsigned char> raw, RxTime) -> std::optional<QByteArray> {
              ++state_->active; ++state_->callbacks;
              Q_EMIT core_->logMessage("probe stream message");
              state_->entered.release();
              acquire(state_->allowCallback);
              require(state_->cleanups == 0 && state_->membersDestroyed == 0, "callback saw destroyed state");
              --state_->active;
              return QByteArray(reinterpret_cast<const char *>(raw.data()), static_cast<qsizetype>(raw.size()));
          }, this)) {}
    ~ProbeDevice() override { PreDestruction(); }
    ProbeCore &device() { return *core_; }
private:
    void PreDestruction() noexcept
    {
        static_assert(!FinalLifecycleLayer<ProbeDevice, decltype(&ProbeDevice::PreDestruction),
                                           HandleBase, DeviceBase>);
        delete core_;
        require(state_->active == 0, "cleanup overlapped receive callback");
        ++state_->cleanups;
    }
    struct Sentinel
    {
        std::shared_ptr<ProbeState> state;
        ~Sentinel()
        {
            require(state->active == 0 && state->cleanups == 1, "member destroyed before shutdown");
            ++state->membersDestroyed;
        }
    };
    std::shared_ptr<ProbeState> state_;
    Sentinel sentinel_;
    ProbeCore *const core_;
};

// 云台族直接继承 Device：缺解析口或缺 Qt 信号覆写都仍是抽象类。
class MissingDecode : public GMBDevice<ProbeHandle, SimGimbalCollector>
{
public:
    MissingDecode() : GMBDevice({}, {}, nullptr) {}
    bool hasSlipRing() const noexcept override { return true; }
    std::shared_ptr<GMBCollector> paramsFor(const PanTiltModel &target, std::chrono::milliseconds hold,
        const double panSpeed, const double tiltSpeed) const override { return this->parametersForModel(target, hold, panSpeed, tiltSpeed); }
};
static_assert(std::is_abstract_v<MissingDecode>);

class WithDecode final : public MissingDecode
{
    Q_OBJECT
public:
    WithDecode()
    {
        QObject::connect(this, &WithDecode::anglesReady, this, [this](RxTime at, double, double, double, double) {
            receivedAt = at;
            receiverThread = QThread::currentThread();
            ++published;
        });
    }
    RxTime receivedAt{};
    QThread *receiverThread = nullptr;
    int published = 0;
    ~WithDecode() override { PreDestruction(); }
Q_SIGNALS:
    void lockChanged(HandleCore::ResourcePhase) override;
    void mountingChanged(const WorldModel &) override;
    void anglesReady(RxTime at, double pan, double tilt, double azimuth, double elevation) override;
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<WithDecode, decltype(&WithDecode::PreDestruction),
                                          HandleBase, DeviceBase>);
        MissingDecode::PreDestruction();
    }
    std::optional<PanTiltModel> decodeStream(std::span<const unsigned char>) override { return PanTiltModel(10, 20); }

};

// 对末端、模板父层和公共基类都不能从外部启动预析构。
template <typename T>
concept PublicPreDestruction = requires(T &device) { device.PreDestruction(); };
static_assert(!PublicPreDestruction<HandleBase> && !PublicPreDestruction<ProbeHandle>);
static_assert(!PublicPreDestruction<DeviceBase>);
static_assert(!PublicPreDestruction<Device<ProbeHandle, ProbeCollector>>);
static_assert(!PublicPreDestruction<DAQDevice<ProbeHandle, SimCardCollector>>);
static_assert(!PublicPreDestruction<GMBDevice<ProbeHandle, SimGimbalCollector>>);
static_assert(!PublicPreDestruction<LidarQDevice<LidarQGeometry::Geo450x200>>);
static_assert(!PublicPreDestruction<ProbeDevice> && !PublicPreDestruction<WithDecode>);
static_assert(!PublicPreDestruction<SqafDevice> && !PublicPreDestruction<McztDevice> && !PublicPreDestruction<SimGimbalDevice>);
static_assert(!PublicPreDestruction<HfnlDevice> && !PublicPreDestruction<SimCardDevice>);
static_assert(!PublicPreDestruction<LidarQ450x200Device> && !PublicPreDestruction<LidarQ640x128Device>);

// 独立 Handle 无 Device 包装，也必须在 stop 返回前等回调退出，并允许随后重连。
void handleShutdown()
{
    std::shared_ptr<ProbeState> state;
    CallbackHandle<ProbeHandle> handle([&](const QByteArray &, RxTime) {
        ++state->active;
        state->entered.release();
        acquire(state->allowCallback);
        ++state->callbacks;
        --state->active;
    });
    handle.close();
    for (int i = 0; i < 3; ++i)
    {
        state = std::make_shared<ProbeState>();
        require(handle.open({state}), "standalone Handle start failed");
        acquire(state->entered);
        std::jthread release([current = state] {
            acquire(current->breaking);
            require(current->active == 1, "Handle stop did not interrupt active callback");
            current->allowCallback.release();
        });
        handle.close();
        release.join();
        require(!handle.isRunning() && !handle.isOpen() && state->active == 0 && state->callbacks == 1,
                "Handle stop returned before callback and connection exited");
        handle.close();
    }
}

// 独立子进程验证错误调用在源头被拒绝，避免 fatal 终止正常生命周期回归。
void handleCloseConstraints()
{
    const auto reject = [](const QString &mode, const QByteArray &message) {
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {mode});
        require(child.waitForFinished(5000), "Handle stop constraint probe timed out");
        require(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 86
                    && child.readAllStandardError().trimmed() == message,
                "Handle did not reject invalid close at its own boundary");
    };
    reject("--reject-foreign-close", "Handle close must run on its owning thread");
    reject("--reject-self-close", "Handle cannot wait for its own receive callback");
}

void callbackShutdown(bool throughBase)
{
    auto state = std::make_shared<ProbeState>();
    auto device = std::make_unique<ProbeDevice>(state);
    require(device->device().open(ProbeParams{state}), "open failed");
    acquire(state->entered);
    int canceled = 0, unlocked = 0, destroyed = 0, transportCleanups = 0;
    QObject::connect(&device->device(), &QObject::destroyed, device.get(), [&] {
        require(state->active == 0 && state->cleanups == 0 && state->membersDestroyed == 0,
                "QObject destruction must follow callback exit and precede derived cleanup");
        ++destroyed;
    });
    auto lock = std::make_shared<DeviceLock>("probe");
    lock->arm([&] { ++unlocked; });
    require(device->device().tryLock(lock), "lock failed");
    const ProbeRequest request{{{'s', 't', 'o', 'p'}}};
    require(device->device().start(std::make_shared<const ProbeCollector>(request), [&](auto result) {
        require(!result && state->active == 1 && state->cleanups == 0 && state->membersDestroyed == 0,
                "close must cancel before break without destroying callback dependencies");
        ++canceled;
    }, lock), "run start failed");
    auto *const core = &device->device();
    QObject::connect(core, &ProbeHandle::enteringTransportCleanup, core, [&] {
        require(canceled == 1 && unlocked == 1 && !core->holder() && state->stops == 1,
                "device must stop the run and release its lock before entering transport cleanup");
        ++transportCleanups;
    }, Qt::DirectConnection);
    std::jthread release([state] {
        acquire(state->breaking);
        require(state->active == 1 && state->cleanups == 0, "shutdown did not wait for callback");
        state->allowCallback.release();
    });
    if (!throughBase) device.reset();
    else
    {
        std::unique_ptr<QObject> base = std::move(device);
        base.reset(); // 虚析构进入末端，外部不调用预析构。
    }
    release.join();
    QCoreApplication::processEvents();
    require(canceled == 1 && unlocked == 1 && transportCleanups == 1 && state->stops == 1
                && destroyed == 1 && state->cleanups == 1 && state->membersDestroyed == 1,
            "shutdown was not exactly once");
}

void connectingShutdown()
{
    auto state = std::make_shared<ProbeState>();
    state->delayOpen = true;
    auto device = std::make_unique<ProbeDevice>(state);
    require(device->device().open(ProbeParams{state}), "open failed");
    acquire(state->opening);
    std::jthread release([state] {
        acquire(state->breaking);
        state->allowOpen.release();
    });
    device.reset();
    release.join();
    require(state->callbacks == 0 && state->cleanups == 1, "callback started after connection shutdown");
}

bool spinUntil(const std::function<bool()> &predicate, int ms = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < ms)
    {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return predicate();
}

// 测试 QML 函数的实际执行线程，不要求信号从主线程发射。
class QmlLogAudit final : public QObject
{
    Q_OBJECT
public:
    QStringList messages;
    Q_INVOKABLE void record(const QString &text)
    {
        require(QThread::currentThread() == QCoreApplication::instance()->thread(), "QML log handler executed on worker");
        messages.append(text);
    }
};

void qmlThreadLogging()
{
    auto state = std::make_shared<ProbeState>();
    ProbeDevice device(state);
    FixedTask task(nullptr);
    QmlLogAudit audit;
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQml
        import Lidar.UI
        QtObject {
            id: root
            required property QtObject source
            required property QtObject audit
            property Connections receiver: Connections {
                target: root.source
                function onLogMessage(message: string) { root.audit.record(message) }
            }
        }
    )", QUrl());
    std::unique_ptr<QObject> panel(component.createWithInitialProperties({
        {"source", QVariant::fromValue(static_cast<QObject *>(&device.device()))},
        {"audit", QVariant::fromValue(static_cast<QObject *>(&audit))}}));
    require(panel != nullptr, "QML log thread probe failed to instantiate");
    require(device.device().thread() == QCoreApplication::instance()->thread(), "Handle source has wrong affinity");
    state->allowCallback.release();
    require(device.device().open(ProbeParams{state}), "log probe open failed");
    acquire(state->entered);
    require(audit.messages.isEmpty(), "worker log executed QML without GUI event delivery");
    require(spinUntil([&] { return audit.messages.size() == 2; }), "QML logs missing or duplicated");
    require(audit.messages[0] == QStringLiteral("设备连接成功") && audit.messages[1] == QStringLiteral("probe stream message"),
            "Handle and stream log ordering changed");
    device.device().close();
    require(spinUntil([&] { return audit.messages.size() == 3; }), "QML shutdown log missing");
    require(audit.messages.back() == QStringLiteral("设备连接断开"), "wrong shutdown log");

    // 同一 QML 处理器直接监听 TaskBase 的运行日志；设置日志由官邸负责。
    audit.messages.clear();
    require(panel->setProperty("source", QVariant::fromValue(static_cast<QObject *>(&task))), "cannot bind TaskBase source");
    Q_EMIT task.logMessage("启动检查");
    task.stop();
    require(audit.messages == QStringList{QStringLiteral("启动检查"), QStringLiteral("没有在跑的任务")},
            "task settings or operation log missing or duplicated");
    TaskBase *source = &task;
    require(source != nullptr, "task log source is not TaskBase");
    std::jthread worker([&] { Q_EMIT source->logMessage("task worker message"); });
    worker.join();
    require(audit.messages.size() == 2, "task worker log executed QML without GUI event delivery");
    require(spinUntil([&] { return audit.messages.size() == 3; }), "task worker log missing or duplicated");
    require(audit.messages.back() == QStringLiteral("task worker message"), "wrong task worker log");
}

void reconnectShutdown()
{
    auto state = std::make_shared<ProbeState>();
    state->reconnect = true;
    auto device = std::make_unique<ProbeDevice>(state);
    state->allowCallback.release();
    require(device->device().open(ProbeParams{state}), "open failed");
    acquire(state->loopExited);
    require(spinUntil([&] { return !device->device().isOpen(); }), "connection did not enter reconnect gap");
    device.reset();
    require(state->callbacks == 1, "reconnected after shutdown");
}

void repeatedConnect()
{
    int angles = 0;
    auto gimbal = std::make_unique<SimGimbalDevice>(nullptr);
    QObject::connect(gimbal.get(), &SimGimbalDevice::anglesReady, gimbal.get(), [&](RxTime, double, double, double, double) { ++angles; });
    for (int i = 0; i < 5; ++i)
    {
        const int before = angles;
        gimbal->open();
        require(spinUntil([&] { return angles > before; }), "reopened gimbal produced no data");
        gimbal->close();
        require(!gimbal->isOpen(), "ordinary close failed");
        QCoreApplication::processEvents();
    }
    gimbal->open();
    require(spinUntil([&] { return gimbal->isOpen(); }), "final reopen failed");
    QThread::msleep(30); // 故意积压主线程角度投递。
    gimbal.reset();
    const int before = angles;
    QCoreApplication::processEvents();
    require(angles == before, "queued pose published after shutdown");
}

void queuedArrivalTime()
{
    WithDecode gimbal;
    const RxTime expected = std::chrono::system_clock::from_time_t(1'700'000'000)
                            + std::chrono::microseconds(123456) + RxTime::duration(1);
    auto source = std::make_shared<ProbeState>();
    source->at = expected;
    require(gimbal.open(ProbeParams{source}), "timestamp probe did not open");
    acquire(source->afterData); // Handle → Device → GMB 投递完成，主线程尚未处理队列。
    source->at += std::chrono::hours(24);
    require(gimbal.published == 0, "pose published before the GUI event queue ran");
    require(spinUntil([&] { return gimbal.published == 1; }), "queued pose was not published");
    require(gimbal.receivedAt == expected, "queued arrival time changed or lost precision");
    require(gimbal.receiverThread == QThread::currentThread(), "pose was not published on the GUI thread");
}

// 线程专项不加载整页；用真实 QML 调用链提供图表数据，后端仍由各自官邸拥有。
std::unique_ptr<QObject> samplingModule(QQmlEngine &engine)
{
    QQmlComponent component(&engine);
    component.setData(R"(
import QtQml
QtObject {
    id: card
    property var chart: null
    property var simCard: null
    property QtObject gimbalDevice: null
    property QtObject gimbal: QtObject {
        function worldHistory(begin, end) { return card.chart ? card.chart.worldHistory(begin, end) : undefined }
    }
    function worldHistory(source, begin, end) { return source.worldHistory(begin, end) }
    property var gimbalWatcher: Connections {
        target: card.gimbalDevice
        function onConnectionChanged(phase) {
            if (phase === 2 || phase === 3)
                card.simCard.removeGimbal(card.gimbalDevice)
        }
    }
})", QUrl());
    std::unique_ptr<QObject> owner(component.create());
    require(owner != nullptr, "sampling QML fixture did not initialize");
    return owner;
}

void liveDevices()
{
    for (int repeat = 0; repeat < 3; ++repeat)
    {
        int frames = 0;
        QQmlEngine engine;
        auto module = samplingModule(engine);
        DeviceFixture hub;
        auto &gimbal = dynamic_cast<SimGimbalDevice &>(hub.gimbals().back().get());
        auto &card = dynamic_cast<SimCardDevice &>(hub.cards().back().get());
        QObject::connect(&card, &SimCardDevice::channelsReady, &card, [&](const SimCardChannels &channels) {
            const auto &values = std::get<0>(*channels).spectrum;
            using Frame = std::remove_cvref_t<decltype(*values)>;
            require(values && Frame::rowAxis.count == SimCardConfig::geometry.row
                    && Frame::ColumnAxisType::count == SimCardConfig::geometry.col
                    && Frame::rowAxis.step == SimCardConfig::gateSpacingM, "invalid live spectrum");
            ++frames;
        });
        AngleChartItem history(gimbal.chartParameters().value("configuration").toMap());
        module->setProperty("chart", QVariant::fromValue(&history));
        gimbal.setParent(module->property("gimbal").value<QObject *>());
        card.setParent(module.get());
        QObject::connect(&gimbal, &SimGimbalDevice::anglesReady, &history, &AngleChartItem::append);
        gimbal.open();
        require(spinUntil([&] {
            const auto now = std::chrono::system_clock::now();
            // 当前时刻通常晚于最后一个样本；查询实际相交的历史窗口。
            return bool(history.worldHistory(now - std::chrono::seconds(1), now));
        }), "no virtual gimbal data");
        card.open();
        require(spinUntil([&] { return card.isOpen(); }), "virtual card did not connect");
        card.startTest(1, false, {});
        require(card.holder().has_value(), "test acquisition did not start");
        require(spinUntil([&] { return frames > 0; }), "no processed spectrum from live DAQ");
        // 自然逆序析构先停虚拟卡，再销毁它借用的云台。
    }
    QCoreApplication::processEvents();
}


// 完成/取消次序由屏障控制，整个断言经过真实 Device、begin、收包线程和主线程交付。
struct FeedGate { QSemaphore entered, proceed; };
class RoutingCollector final : public DAQCollector
{
public:
    [[nodiscard]] bool settled() const override { return frame_.has_value(); }
    RoutingCollector(const DAQParamsKey &, int seconds, Runtime timing = {})
        : DAQCollector(std::move(timing)), accumSec(seconds) {}
    const int accumSec;
    [[nodiscard]] std::shared_ptr<RoutingCollector> makeSelf() const
    {
        return std::make_shared<RoutingCollector>(static_cast<const DAQParamsKey &>(*this), accumSec, runtime);
    }

    const QByteArray &constFrame() const { return *frame_; }
    std::vector<std::vector<unsigned char>> buildStart() const override { return {{'s', 't', 'a', 'r', 't'}}; }
    std::vector<std::vector<unsigned char>> buildStop() const override { return {{'s', 't', 'o', 'p'}}; }
    int timeoutMs() const override { return NoWatchdogMs; } // 测试型号常量：不设看门狗
private:
    std::optional<QByteArray> frame_;
    void onFeed(const Feed &item, const RxTime at) override
    {
        frame_.emplace(reinterpret_cast<const char *>(item.data()), static_cast<qsizetype>(item.size()));
        frameTime_ = at;
    }
};
Q_DECLARE_METATYPE(std::shared_ptr<const RoutingCollector>)

// 机制专项不经型号造参数：自行派生通行证（通行证只防误用，不防刻意派生）。
struct TestDaqKey : DAQParamsKey { TestDaqKey() {} };
std::shared_ptr<RoutingCollector> daqParams(const int accumSec = 0, std::optional<WorldModel> pose = std::nullopt,
                        std::optional<std::filesystem::path> saveRoot = std::nullopt, std::string sessionDir = {}, const bool sync = false)
{
    auto request = std::make_shared<RoutingCollector>(TestDaqKey{}, accumSec);
    request->runtime = {std::move(pose), std::move(saveRoot), std::move(sessionDir), sync};
    return request;
}

// 接入约束检查实际声明来源：正常继承及 using 均可，同名隐藏和追加重载不可；且必须能由本族参数构造。
struct InheritedFeed : DAQCollector
{
    [[nodiscard]] std::shared_ptr<InheritedFeed> makeSelf() const;
    std::vector<std::vector<unsigned char>> buildStart() const override;
    int timeoutMs() const override;
    bool settled() const override;
private:
    void onFeed(const Feed &, RxTime) override;
};
struct UsingFeed : InheritedFeed
{
    [[nodiscard]] std::shared_ptr<UsingFeed> makeSelf() const;
    using InheritedFeed::InheritedFeed;
    using InheritedFeed::feed;
};
struct HiddenFeed : InheritedFeed
{
    [[nodiscard]] std::shared_ptr<HiddenFeed> makeSelf() const;
    using InheritedFeed::InheritedFeed;
    bool feed(const Feed &, RxTime);
};
struct OverloadedFeed : InheritedFeed
{
    [[nodiscard]] std::shared_ptr<OverloadedFeed> makeSelf() const;
    using InheritedFeed::InheritedFeed;
    using InheritedFeed::feed;
    bool feed(Feed &&, RxTime);
};
struct MissingTypedClone : InheritedFeed
{
    MissingTypedClone();
};
static_assert(DAQCollectorLike<InheritedFeed>);
static_assert(CollectorLike<UsingFeed>);
static_assert(!CollectorLike<HiddenFeed> && !CollectorLike<OverloadedFeed>);
static_assert(!CollectorLike<int>);
static_assert(!DAQCollectorLike<DAQCollector> && !DAQCollectorLike<MissingTypedClone>);
static_assert(DAQCollectorLike<RoutingCollector>);
static_assert(DAQCollectorLike<HfnlCollector> && DAQCollectorLike<SimCardCollector>);
static_assert(DAQCollectorLike<LidarQ450x200Collector> && DAQCollectorLike<LidarQ640x128Collector>);
static_assert(!std::same_as<LidarQ450x200Collector, LidarQ640x128Collector>);
static_assert(GMBCollectorLike<SqafCollector> && GMBCollectorLike<McztCollector> && GMBCollectorLike<SimGimbalCollector>);
static_assert(!std::same_as<SqafCollector, McztCollector> && !std::same_as<SqafCollector, SimGimbalCollector>);

template <class C>
struct FrameAudit
{
    std::mutex mutex;
    std::vector<std::shared_ptr<const C>> frames;
    std::vector<std::shared_ptr<const C>> snapshot()
    {
        const std::lock_guard guard(mutex);
        return frames;
    }
};
using ConsumeAudit = FrameAudit<RoutingCollector>;
// 此测试设备只审计原始字节的交付次序，完成帧在主线程先入账、再发 submitted。
class RoutingDAQ final : public DAQDevice<ProbeHandle, RoutingCollector>
{
    Q_OBJECT
public:
    explicit RoutingDAQ(std::shared_ptr<ConsumeAudit> audit)
        : DAQDevice({}, {}, nullptr), audit_(std::move(audit)) {}
    ~RoutingDAQ() override { PreDestruction(); }
    // 测试型号约定：累积时间为负即参数不合本型号，paramsFor 拒绝。
    std::shared_ptr<DAQCollector> paramsFor(int accumSec) const override
    {
        if (accumSec < 0) return {};
        return this->parametersForModel(accumSec);
    }
Q_SIGNALS:
    void submitted(const std::shared_ptr<const RoutingCollector> &frame);
    void lockChanged(HandleCore::ResourcePhase) override;
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<RoutingDAQ, decltype(&RoutingDAQ::PreDestruction),
                                          HandleBase, DeviceBase>);
        DAQDevice::PreDestruction();
    }
    void onConsume(const std::shared_ptr<const RoutingCollector> &frame) override
    {
        require(QThread::currentThread() == QCoreApplication::instance()->thread(), "consume left the GUI thread");
        require(frame && frame->settled(), "consume received unfinished collector");
        {
            const std::lock_guard guard(audit_->mutex);
            audit_->frames.push_back(frame);
        }
        Q_EMIT submitted(frame);
    }
    const std::shared_ptr<ConsumeAudit> audit_;
};

// 机制专项的请求：看门狗时限、进料闸门与随帧带回的上下文都在参数里，看门狗按同一参数另造的重试斗与首斗一致。
struct TimedRequest
{
    int timeoutMs = NoWatchdogMs;
    std::shared_ptr<FeedGate> gate;
    std::string sessionDir;
    bool sync = false;
    std::optional<WorldModel> pose;
    std::optional<std::filesystem::path> saveRoot;
};

// 每口即一整帧；闸门在收包线程进料处阻塞，供专项卡住某次尝试。
class TimedCollector final : public Collector<QByteArray>
{
public:
    TimedCollector(const TimedRequest &request) : parameters(request) {}
    TimedRequest parameters;
    [[nodiscard]] std::shared_ptr<TimedCollector> makeSelf() const
    {
        return std::make_shared<TimedCollector>(parameters);
    }
    bool settled() const override { return frame_.has_value(); }
    const QByteArray &constFrame() const { return *frame_; }
    std::vector<std::vector<unsigned char>> buildStart() const override { return {{'s', 't', 'a', 'r', 't'}}; }
    static std::vector<std::vector<unsigned char>> buildStop() { return {{'s', 't', 'o', 'p'}}; }
    int timeoutMs() const override { return parameters.timeoutMs; }
private:
    void onFeed(const QByteArray &item, RxTime) override
    {
        if (parameters.gate) { parameters.gate->entered.release(); acquire(parameters.gate->proceed); }
        frame_ = item;
    }
    std::optional<QByteArray> frame_;
};
Q_DECLARE_METATYPE(std::shared_ptr<const TimedCollector>)
std::shared_ptr<TimedCollector> timedPrototype(int timeoutMs, TimedRequest request = {})
{
    request.timeoutMs = timeoutMs;
    return std::make_shared<TimedCollector>(request);
}
using TimedAudit = FrameAudit<TimedCollector>;

// 看门狗 / 运行槽机制专项的设备：直接是 DeviceCore 的 Device，完成帧在主线程先入账、再发 submitted。
class TimedCore final : public Device<ProbeHandle, TimedCollector>
{
    Q_OBJECT
public:
    explicit TimedCore(std::shared_ptr<TimedAudit> audit) : Device({}, {}, nullptr), audit_(std::move(audit)) {}
    ~TimedCore() override { PreDestruction(); }
Q_SIGNALS:
    void submitted(const std::shared_ptr<const TimedCollector> &frame);
    void lockChanged(HandleCore::ResourcePhase) override;
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<TimedCore, decltype(&TimedCore::PreDestruction),
                                          HandleBase, DeviceBase>);
        Device::PreDestruction();
    }
    std::optional<QByteArray> onStream(std::span<const unsigned char> raw, RxTime) override
    {
        // 此探针 Collector 留存整帧供排队消费，进入收集器前取得字节所有权。
        return QByteArray(reinterpret_cast<const char *>(raw.data()), static_cast<qsizetype>(raw.size()));
    }
    void onConsume(const std::shared_ptr<const TimedCollector> &frame) override
    {
        require(QThread::currentThread() == QCoreApplication::instance()->thread(), "consume left the GUI thread");
        require(frame && frame->settled(), "consume received unfinished collector");
        {
            const std::lock_guard guard(audit_->mutex);
            audit_->frames.push_back(frame);
        }
        Q_EMIT submitted(frame);
    }
    const std::shared_ptr<TimedAudit> audit_;
};

// 没有处理线程：测试采集的完成帧在主线程消费；析构先撤测试协程，再停 Handle。
void daqTestShutdown()
{
    auto receive = std::make_shared<ProbeState>();
    receive->waitData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    auto device = std::make_unique<RoutingDAQ>(audit);
    require(device->open(ProbeParams{receive}) && spinUntil([&] { return device->isOpen(); }), "DAQ open failed");
    device->startTest(1, false, {}, "ProbeTest");
    require(device->holder().has_value(), "DAQ test start failed");
    receive->allowData.release();
    require(spinUntil([&] { return audit->snapshot().size() == 1; }), "test frame was not consumed");
    int transportCleanups = 0;
    auto *const card = device.get();
    QObject::connect(card, &ProbeHandle::enteringTransportCleanup, card, [card, &receive, &transportCleanups] {
        require(!card->holder(), "single-card test still held its lock on entry to transport cleanup");
        require(receive->stops == 1, "single-card test must send exactly one stop before transport cleanup");
        ++transportCleanups;
    }, Qt::DirectConnection);
    device.reset();
    require(transportCleanups == 1 && receive->stops == 1, "DAQ destruction must enter and stop its transport exactly once");
}

void queuedCompletionDestruction()
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    auto device = std::make_unique<RoutingDAQ>(audit);
    require(device->open(ProbeParams{state}) && spinUntil([&] { return device->isOpen(); }), "queued completion open failed");
    require(device->begin(daqParams(1), [](auto) { qFatal("completion delivered after device destruction"); }, {}),
            "queued completion start failed");
    state->allowData.release();
    acquire(state->afterData); // 帧已完成，消息还在 GUI 队列，退出策略允许放弃这一帧。
    device.reset();
    QCoreApplication::processEvents();
    require(audit->snapshot().empty(), "destroyed device submitted queued completion");
}

void acquisitionStartAndSaveSnapshot()
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = true;
    state->repeatData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    RoutingDAQ card(audit);
    int statusChanges = 0;
    QObject::connect(&card, &RoutingDAQ::lockChanged, &card, [&] { ++statusChanges; });
    card.cancelTest();
    card.cancelTest();
    require(statusChanges == 0 && !card.holder().has_value(), "idle cancel changed device state");
    require(card.open(ProbeParams{state}) && spinUntil([&] { return card.isOpen(); }), "save probe open failed");
    state->sendSucceeds = false;
    bool called = false;
    require(card.begin(daqParams(1), [&](auto frame) { require(!frame, "canceled failed send produced data"); called = true; }, {}) && !called,
            "failed command without watchdog rejected an admitted request");
    card.stop({});
    require(called, "failed send request was not retained for cancellation");
    state->sendSucceeds = true;
    card.startTest(1, true, {}, "ProbeTest");
    require(!card.holder().has_value() && state->starts == 1, "empty save URL started acquisition");
    const auto owner = std::make_shared<DeviceLock>("other owner");
    require(card.tryLock(owner), "failed to reserve the card");
    std::vector<std::string> startLogs;
    const auto logConnection = QObject::connect(&card, &RoutingDAQ::logMessage, &card,
        [&](const std::string &message) { startLogs.push_back(message); });
    card.startTest(1, false, {}, "ProbeTest");
    QObject::disconnect(logConnection);
    require(startLogs.empty() && state->starts == 1
            && card.holder() == owner->holder(), "busy card issued a request, changed owners or reported a guessed cause");
    card.releaseLock(owner);
    int accumSec = 3;
    std::string sessionDir = "ProbeTest";
    auto folder = std::filesystem::path(QDir::tempPath().toStdString()) / "测试 空格#100%";
    for (const bool save : {true, false})
    {
        const auto expectedDirectory = folder;
        const int expectedAccumulation = accumSec;
        const auto expectedSession = sessionDir;
        card.startTest(accumSec, save, folder, sessionDir);
        sessionDir = "NextTest";
        require(card.holder().has_value(), "test start did not own lock");
        const int starts = state->starts;
        card.startTest(accumSec, save, folder, sessionDir);
        require(state->starts == starts && card.holder() == "设备控制",
                "second start replaced a pending single-card acquisition");
        // 调用者继续编辑；协程不得回读调用者，也不得引用参数的临时对象。
        folder = std::filesystem::path(QDir::tempPath().toStdString()) / "下次采集";
        ++accumSec;
        for (int i = 0; i < 2; ++i)
        {
            const auto count = audit->snapshot().size();
            state->allowData.release();
            acquire(state->afterData);
            require(spinUntil([&] { return audit->snapshot().size() == count + 1; }), "test frame not consumed");
            const auto frame = audit->snapshot().back();
            require(frame->accumSec == expectedAccumulation && frame->runtime.sessionDir == expectedSession
                    && frame->runtime.saveRoot.has_value() == save
                    && (!save || *frame->runtime.saveRoot == expectedDirectory),
                    "test loop did not retain clicked accumulation and save snapshot");
        }
        card.cancelTest();
        require(!card.holder().has_value(), "test stop retained lock");
        const int afterCancel = statusChanges;
        card.cancelTest();
        require(statusChanges == afterCancel, "repeated cancel released the lock twice");
    }
    state->sendSucceeds = false;
    card.startTest(1, false, {}, "ProbeTest");
    require(card.holder().has_value(), "failed send prematurely ended test");
    card.cancelTest();
    require(!card.holder().has_value(), "canceling failed send retained lock");
    const int afterFailure = statusChanges;
    card.cancelTest();
    require(statusChanges == afterFailure, "canceling a finished coroutine changed device state");
}

// 借用者仍存活时先删除设备，不能依赖静态装配中的销毁顺序。
void borrowedDeviceDestruction()
{
    for (const bool removeGimbal : {true, false})
    {
        QQmlEngine engine;
        auto module = samplingModule(engine);
        auto gimbal = std::make_unique<SimGimbalDevice>(module->property("gimbal").value<QObject *>());
        auto card = std::make_unique<SimCardDevice>(SimCardDevice::Mounts{*gimbal}, module.get());
        module->setProperty("simCard", QVariant::fromValue(card.get()));
        module->setProperty("gimbalDevice", QVariant::fromValue(gimbal.get()));
        FixedTask task(nullptr);
        ObservedRun progress(task);
        auto *mountIdentity = gimbal.get();
        auto *cardIdentity = card.get();
        task.addGimbal(gimbal.get());
        task.addCard(card.get());
        QSignalSpy removed(&task, &TaskBase::deviceRemoved);
        AngleChartItem history(gimbal->chartParameters().value("configuration").toMap());
        module->setProperty("chart", QVariant::fromValue(&history));
        QObject::connect(gimbal.get(), &SimGimbalDevice::anglesReady, &history, &AngleChartItem::append);
        gimbal->open();
        card->open();
        require(spinUntil([&] {
            const auto now = std::chrono::system_clock::now();
            return card->isOpen()
                && bool(history.worldHistory(now - std::chrono::seconds(1), now));
        }), "device destruction fixtures did not connect");
        require(task.start(mountIdentity, {cardIdentity}, {17.0}, 60.0, 1, 2, false, {}, 0, 0) && progress.latest.running(), "device destruction task did not start");
        if (removeGimbal)
        {
            gimbal.reset();
            require(!progress.latest.running() && removed.count() == 1 && removed[0][0].value<QObject *>() == mountIdentity
                    && !task.start(mountIdentity, {cardIdentity}, {17.0}, 60.0, 1, 2, false, {}, 0, 0), "task retained destroyed gimbal");
            require(!card->isOpen() && card->mountOptions().isEmpty(), "simulator retained destroyed mount");
        }
        else
        {
            card.reset();
            require(!progress.latest.running() && removed.count() == 1 && removed[0][0].value<QObject *>() == cardIdentity
                    && !task.start(mountIdentity, {cardIdentity}, {17.0}, 60.0, 1, 2, false, {}, 0, 0), "task retained destroyed card");
            require(!gimbal->holder().has_value(), "surviving gimbal remained locked");
        }
        QCoreApplication::processEvents();
    }
}

void collectorParameterContracts()
{
    // 型号公开构造按请求参数造出完整、可写、带上下文的新斗；看门狗以同一参数另造独立的重试斗。
    const auto checkConstruction = []<typename C>() {
        auto prototype = std::make_shared<C>(TestDaqKey{}, 3);
        prototype->runtime = {WorldModel(10, 20), std::filesystem::path("."), "request-context", true};
        const auto context = prototype->runtime;
        const auto frame = prototype->makeSelf();
        prototype->runtime = {};
        require(frame && !frame->settled(), "request parameters did not construct a fresh collector");
        const auto &received = frame->runtime;
        require(received.pose && received.pose->azimuth() == 10 && received.pose->elevation() == 20
                && received.saveRoot == context.saveRoot && received.sessionDir == context.sessionDir && received.sync,
                "collector construction lost acquisition context");
        const auto runtime = frame->makeSelf();
        require(runtime && runtime.get() != frame.get() && !runtime->settled()
                && runtime->runtime.sessionDir == context.sessionDir,
                "request parameters did not construct an independent retry collector");
    };
    checkConstruction.template operator()<HfnlCollector>();
    checkConstruction.template operator()<LidarQ450x200Collector>();
    checkConstruction.template operator()<LidarQ640x128Collector>();
    checkConstruction.template operator()<SimCardCollector>();
    // 族入口接收 Collector 原型；接单时检查型号并创建本次尝试。
    static_assert(requires(DAQFamily &d, std::shared_ptr<const DAQCollector> p) { d.begin(p, DoneFn<DAQCollector>{}, {}); });
    static_assert(requires(GMBFamily &g, std::shared_ptr<const GMBCollector> p) { g.begin(p, DoneFn<GMBCollector>{}, {}); });
}

// 在线替换只由准入权限决定；未完成的旧请求不交付，定时策略完全取新请求。
void onlineReplacement()
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = state->repeatData = true;
    auto audit = std::make_shared<TimedAudit>();
    TimedCore owner(audit);
    auto &core = owner;
    QString failure;
    QObject::connect(&core, &TimedCore::logMessage, &owner,
                     [&](const std::string &utf8Message) { const QString text = QString::fromUtf8(utf8Message.data(), qsizetype(utf8Message.size())); failure = text; });
    require(!core.start(timedPrototype(NoWatchdogMs), [](auto) {}, {}) && failure.contains(QStringLiteral("未连接")),
            "disconnected device accepted a request or missed its admission log");
    require(core.open(ProbeParams{state}) && spinUntil([&] { return core.isOpen(); }), "replacement open failed");
    const auto lock = std::make_shared<DeviceLock>("replacement");
    const auto other = std::make_shared<DeviceLock>("other");
    require(core.tryLock(lock), "replacement lock failed");
    int oldDone = 0, nextDone = 0;
    require(core.start(timedPrototype(200), [&](auto) { ++oldDone; }, lock), "first request failed");
    require(!core.start(timedPrototype(NoWatchdogMs), [](auto) {}, other) && failure.contains(QStringLiteral("占用")), "foreign lock bypassed admission");
    require(state->starts == 1, "rejected replacement sent commands");
    const auto prototype = timedPrototype(1000);
    prototype->parameters.sessionDir = "submitted";
    require(core.start(prototype, [&](std::shared_ptr<const TimedCollector> completed) {
        require(completed && completed != prototype && completed->parameters.sessionDir == "submitted",
                "watchdog used a later prototype or delivered the prototype itself");
        ++nextDone;
    }, lock), "same lock replacement rejected");
    prototype->parameters.sessionDir = "next-beam";
    QElapsedTimer elapsed; elapsed.start();
    while (elapsed.elapsed() < 350) { QCoreApplication::processEvents(); QThread::msleep(1); }
    require(state->starts == 2 && oldDone == 0, "old timed request survived replacement");
    require(spinUntil([&] { return state->starts >= 3; }), "new timeout did not retry");
    state->allowData.release(); acquire(state->afterData);
    require(spinUntil([&] { return nextDone == 1 && audit->snapshot().size() == 1; }), "replacement result not delivered");
    require(oldDone == 0 && !prototype->settled() && prototype->parameters.sessionDir == "next-beam",
            "superseded request delivered or worker fed the prototype");
    core.releaseLock(lock);
    for (const bool sendSucceeds : {true, false})
    {
        require(core.start(timedPrototype(40), [](auto) {}, {}), "unlocked timed request failed");
        state->sendSucceeds = sendSucceeds;
        int canceled = 0;
        require(core.start(timedPrototype(NoWatchdogMs), [&](auto frame) { require(!frame, "unexpected untimed frame"); ++canceled; }, {}), "untimed replacement rejected after admission");
        const int sent = state->starts;
        elapsed.restart();
        while (elapsed.elapsed() < 120) { QCoreApplication::processEvents(); QThread::msleep(1); }
        require(state->starts == sent && canceled == 0, "untimed replacement retried or canceled itself");
        state->sendSucceeds = true;
        core.stop({});
        require(canceled == 1, "untimed request was not retained for explicit cancellation");
    }
    core.close();
}

void oldCompletionWatchdog(bool timedNext, bool stopBeforeNext)
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = true;
    auto audit = std::make_shared<TimedAudit>();
    TimedCore device(audit);
    require(device.open(ProbeParams{state}) && spinUntil([&] { return device.isOpen(); }), "routing open failed");
    int done = 0, submitted = 0;
    QObject::connect(&device, &TimedCore::submitted, &device, [&](const auto &) {
        require(QThread::currentThread() == device.thread(), "onConsume was not triggered on GUI");
        ++submitted;
    });
    const TimedRequest context{NoWatchdogMs, {}, "old-completed-frame", true, WorldModel(10, 20), std::filesystem::path(".")};
    require(device.start(timedPrototype(timedNext ? 1000 : 30, context), [&](auto frame) {
        require(frame && submitted == 1, "completion preceded onConsume"); ++done;
    }, {}), "old run failed");
    state->allowData.release();
    acquire(state->afterData); // 完成已排队，GUI 尚未执行。
    require(submitted == 0 && done == 0, "completion did not cross GUI queue");
    if (stopBeforeNext) device.stop({});
    require(device.start(timedPrototype(timedNext ? 30 : NoWatchdogMs), [](auto) {}, {}), "new run failed");
    require(spinUntil([&] { return done == 1 && audit->snapshot().size() == 1; }), "completed frame lost on restart");
    if (timedNext)
        require(spinUntil([&] { return state->starts >= 3; }), "old completion stopped new watchdog");
    else
    {
        QElapsedTimer wait; wait.start();
        while (wait.elapsed() < 70) { QCoreApplication::processEvents(); QThread::msleep(1); }
        require(state->starts == 2, "old timer retried a no-watchdog run");
    }
    const auto frames = audit->snapshot();
    require(frames[0]->parameters.sessionDir == context.sessionDir && frames[0]->parameters.sync
            && frames[0]->parameters.pose && frames[0]->parameters.saveRoot && frames[0]->constFrame() == "frame",
            "retry lost frame context or payload");
    device.stop({});
    QCoreApplication::processEvents();
    require(submitted == 1 && audit->snapshot().size() == 1, "unfinished run consumed or completed frame duplicated");
}

void queuedCompletionsWatchdog()
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = true;
    state->repeatData = true;
    auto audit = std::make_shared<TimedAudit>();
    TimedCore device(audit);
    require(device.open(ProbeParams{state}) && spinUntil([&] { return device.isOpen(); }), "queued completions open failed");
    int submitted = 0, done = 0;
    QObject::connect(&device, &TimedCore::submitted, &device, [&](const auto &) { ++submitted; });
    for (int i = 0; i < 2; ++i)
    {
        const TimedRequest context{NoWatchdogMs, {}, std::to_string(i)};
        require(device.start(timedPrototype(1000, context), [&, i](auto frame) {
            require(frame && submitted == i + 1 && done == i,
                    "queued frames were lost, duplicated or notified before consumption");
            ++done;
            // 两次收包均已完成，首条消息见空槽；随后在完成回调中启动第三次采集。
            if (i == 0)
                require(device.start(timedPrototype(30), [](auto) {}, {}),
                        "completion callback could not start the next run");
        }, {}), "queued completion begin failed");
        state->allowData.release();
        acquire(state->afterData); // 不处理主线程事件，两条完成消息都留在队列。
    }
    require(submitted == 0 && done == 0 && state->starts == 2, "completion escaped the GUI queue");
    require(spinUntil([&] { return done == 2 && audit->snapshot().size() == 2; }), "queued frames not consumed");
    // 第二条旧消息见第三次采集仍在运行，必须保留其看门狗，使它能够重试。
    require(spinUntil([&] { return state->starts >= 4; }), "queued completion stopped the reentrant run watchdog");
    device.stop({});
    QCoreApplication::processEvents();
    const auto frames = audit->snapshot();
    require(submitted == 2 && done == 2 && frames.size() == 2
            && frames[0]->parameters.sessionDir == "0" && frames[1]->parameters.sessionDir == "1",
            "queued completions lost identity or consumed an unfinished retry");
}

void staleAttemptDoesNotConsume(bool replaceOnline = false)
{
    auto state = std::make_shared<ProbeState>(); state->waitData = true;
    auto audit = std::make_shared<TimedAudit>();
    auto gate = std::make_shared<FeedGate>();
    TimedCore device(audit);
    require(device.open(ProbeParams{state}) && spinUntil([&] { return device.isOpen(); }), "stale attempt open failed");
    require(device.start(std::make_shared<TimedCollector>(TimedRequest{30, gate}), [](auto) {}, {}), "stale attempt begin failed");
    state->allowData.release(); acquire(gate->entered);
    if (replaceOnline)
        require(device.start(timedPrototype(NoWatchdogMs), [](auto) {}, {}), "online replacement of blocked attempt failed");
    else
        require(spinUntil([&] { return state->starts >= 2; }), "watchdog did not replace blocked attempt");
    gate->proceed.release(); acquire(state->afterData);
    device.stop({}); QCoreApplication::processEvents();
    require(audit->snapshot().empty(), "superseded attempt was consumed");
}

struct GroupAudit {
    std::weak_ptr<const DeviceLock> requestLock;
    bool returned = false, success = false;
    DeviceCoro run(std::shared_ptr<DeviceLock> lock, DeviceCoro::DeviceList, RunAwaiter<DAQFamily>::Requests);
};
DeviceCoro GroupAudit::run(std::shared_ptr<DeviceLock> lock, DeviceCoro::DeviceList, RunAwaiter<DAQFamily>::Requests requests)
{
    if (!lock) co_return;
    require(lock != nullptr, "pair lock failed");
    requestLock = lock;
    using Wait = RunAwaiter<DAQFamily>;
    const auto frames = co_await Wait(lock, std::move(requests));
    returned = true;
    success = !frames.empty();
}
void partialGroupCompletion(int mode)
{
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = true;
    sb->repeatData = mode == 3; // 此场景关闭时只退出；mode 4 在关闭唤醒时交出最后一帧。
    auto aa = std::make_shared<ConsumeAudit>(), ab = std::make_shared<ConsumeAudit>();
    RoutingDAQ a(aa), b(ab);
    require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen(); }), "pair open failed");
    GroupAudit audit;
    std::unique_ptr<DeviceCoro> group(new DeviceCoro(audit.run(std::make_unique<DeviceLock>("pair"), {a, b},
        {{daqParams(1, std::nullopt, std::nullopt, "A"), a}, {daqParams(1, std::nullopt, std::nullopt, "B"), b}})));
    require(!group->done(), "pair finished before its first frame");
    sa->allowData.release(); acquire(sa->afterData); // A 已完成但消息未送达。
    if (mode == 0) { sb->allowData.release(); acquire(sb->afterData); }
    else if (mode == 1) b.stop(audit.requestLock.lock()); // B 失败，整组返回空。
    else if (mode == 3 || mode == 4) b.close(); // 关闭前同步撤单；A 已完成仍消费，B 关闭中才收到的帧不再消费。
    else group.reset(); // 任务取消，等待器先被销毁。
    const size_t expectedB = mode == 0 ? 1u : 0u;
    require(spinUntil([&] { return audit.returned && aa->snapshot().size() == 1 && ab->snapshot().size() == expectedB; }), "completed frame lost after group exit");
    if (mode == 0) require(audit.returned && audit.success, "completed pair did not finish");
    else if (mode == 1 || mode == 3 || mode == 4) require(audit.returned && !audit.success, "partial failure reported success");
    else require(audit.returned && !audit.success, "canceled group did not exit with failure");
    require(ab->snapshot().size() == expectedB, "B consumption did not match completed state");
    QCoreApplication::processEvents();
    require(aa->snapshot().size() == 1, "A consumed twice");
}

struct RejectedRequestAudit
{
    std::function<void()> beforeSubmit;
    int returns = 0;
    bool success = true;
    template <typename FamilyT>
    DeviceCoro run(std::shared_ptr<DeviceLock> lock, DeviceCoro::DeviceList, typename RunAwaiter<FamilyT>::Requests requests)
    {
        if (!lock) co_return;
        if (beforeSubmit) beforeSubmit();
        require(lock != nullptr, "rejected request fixture failed to lock");
        const auto frames = co_await RunAwaiter<FamilyT>(lock, std::move(requests));
        ++returns;
        success = !frames.empty();
    }
};

static_assert(!std::is_constructible_v<DeviceCoro, std::coroutine_handle<DeviceCoro::promise_type>>);
static_assert(!std::is_default_constructible_v<DeviceCoro>);
static_assert(!std::is_constructible_v<RunAwaiter<GMBFamily>, std::shared_ptr<DeviceLock>, DAQFamily &, std::shared_ptr<GMBCollector>>);
static_assert(!std::is_constructible_v<RunAwaiter<DAQFamily>, std::shared_ptr<DeviceLock>,
                                       RunAwaiter<GMBFamily>::Requests>);

struct CoroContractAudit
{
    int returns = 0;
    bool success = false;
    std::weak_ptr<const DeviceLock> requestLock;
    RunAwaiter<DAQFamily>::Requests results;

    DeviceCoro run(std::shared_ptr<DeviceLock> lock, DeviceCoro::DeviceList, RunAwaiter<DAQFamily>::Requests requests)
    {
        if (!lock) co_return;
        require(lock->holder() == "coro contracts", "moved request lost its holder name");
        requestLock = lock;
        results = co_await RunAwaiter<DAQFamily>(lock, std::move(requests));
        ++returns;
        success = !results.empty();
    }
};

struct SingleAwaiterAudit
{
    std::weak_ptr<const DAQCollector> result;
    int returns = 0;
    bool success = false;
    std::weak_ptr<const DeviceLock> requestLock;

    DeviceCoro run(std::shared_ptr<DeviceLock> lock, DeviceCoro::DeviceList, DAQFamily &card, std::shared_ptr<DAQCollector> request)
    {
        if (!lock) co_return;
        require(lock != nullptr, "single handoff lock missing");
        requestLock = lock;
        RunAwaiter<DAQFamily>::Requests requests{{std::move(request), card}};
        const auto frames = co_await RunAwaiter<DAQFamily>(lock, std::move(requests));
        ++returns;
        success = !frames.empty();
        if (success)
        {
            require(frames.size() == 1 && &frames.front().device.get() == &card && frames.front().front(), "single-device handoff lost the collector");
            result = frames.front().front();
        }
    }
};

void awaiterHandoffs()
{
    // 单设备构造覆盖成功和取消；原型移交设备，等待器只接收本轮的完成帧。
    for (const bool cancel : {false, true})
    {
        auto state = std::make_shared<ProbeState>();
        state->waitData = state->repeatData = true;
        auto consumed = std::make_shared<ConsumeAudit>();
        RoutingDAQ card(consumed);
        require(card.open(ProbeParams{state}) && spinUntil([&] { return card.isOpen(); }), "single handoff open failed");
        SingleAwaiterAudit audit;
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(audit.run(
            std::make_unique<DeviceLock>("single handoff"), {card}, card, daqParams(1))));
        require(!group->done(), "single handoff finished before completion");
        {
            std::shared_ptr<const DeviceLock> token = audit.requestLock.lock();
            if (cancel)
                group.reset();
            else
            {
                state->allowData.release();
                acquire(state->afterData);
                require(spinUntil([&] { return audit.returns == 1 && consumed->snapshot().size() == 1; }),
                        "single handoff did not deliver completion");
                require(audit.result.lock() == consumed->snapshot().front(), "device and waiter returned different collectors");
            }
            require(audit.returns == 1 && audit.success == !cancel && !card.holder().has_value(), "single handoff exit changed");
            require(state->stops == (cancel ? 1 : 0), "single handoff stopped wrong request");
            require(token && card.tryLock(token), "could not reinstall the single handoff token");
            card.releaseLock(token);
            require(!card.holder() && audit.returns == 1, "late device notification repeated single handoff");
        }
        group.reset();
        require(audit.requestLock.expired(), "single handoff leaked its lock");
    }

    // 首个完成消息只回填结果；全部设备交回结果后，批次才完成。
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
    require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen(); }),
            "completion aggregation open failed");
    bool submittedA = false;
    QObject::connect(&a, &RoutingDAQ::submitted, &a, [&](auto) { submittedA = true; });
    CoroContractAudit audit;
    DeviceCoro group(audit.run(std::make_unique<DeviceLock>("coro contracts"), {a, b}, {{daqParams(), a}, {daqParams(), b}}));
    require(!group.done(), "batch finished before its first frame");
    sa->allowData.release(); acquire(sa->afterData);
    require(spinUntil([&] { return submittedA; }), "first completion was not delivered");
    require(audit.returns == 0,
            "aggregation finished before every result arrived");
    sb->allowData.release(); acquire(sb->afterData);
    require(spinUntil([&] { return audit.returns == 1; }) && audit.success && audit.results.size() == 2,
            "non-null results did not complete the batch");
    qInfo("PASS: moved lock handoff, single-device success/cancel, ledger request lifetime, non-null aggregation, result-based cleanup");
}

void requestResubmission()
{
    // 取消本次请求须撤掉新斗；同一份参数再次提交仍是新请求。
    {
        auto state = std::make_shared<ProbeState>();
        state->waitData = state->repeatData = true;
        RoutingDAQ card(std::make_shared<ConsumeAudit>());
        require(card.open(ProbeParams{state}) && spinUntil([&] { return card.isOpen(); }), "reuse cancellation open failed");
        const auto request = daqParams(1);
        CoroContractAudit audit;
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(audit.run(
            std::make_unique<DeviceLock>("coro contracts"), {card}, {{request, card}})));
        require(!group->done() && state->starts == 1, "reuse request did not suspend");
        std::shared_ptr<const DeviceLock> token = audit.requestLock.lock();
        group.reset();
        require(audit.returns == 1 && !audit.success && !card.holder().has_value() && state->stops == 1,
                "cancellation left the request running");
        require(token && card.tryLock(token), "could not reinstall the cancelled request token");
        card.releaseLock(token);
        require(!card.holder() && audit.returns == 1 && state->stops == 1,
                "late device notification changed the cancelled request");
        require(card.begin(request, [](auto) {}, {}), "canceled request still occupies device run slot");
        card.stop({});
    }

    // 先到 B 的结果不能让批次提前完成；结果是本轮新消费的成品。
    {
        auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
        sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
        auto ca = std::make_shared<ConsumeAudit>(), cb = std::make_shared<ConsumeAudit>();
        RoutingDAQ a(ca), b(cb);
        require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen(); }),
                "reuse pair open failed");
        CoroContractAudit audit;
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(audit.run(
            std::make_unique<DeviceLock>("coro contracts"), {a, b}, {{daqParams(), a}, {daqParams(), b}})));
        sb->allowData.release(); acquire(sb->afterData);
        QCoreApplication::sendPostedEvents(&b, QEvent::MetaCall);
        require(!group->done() && audit.returns == 0 && a.holder().has_value() && b.holder().has_value() && ca->snapshot().empty(),
                "batch completed before A delivered its result");
        sa->allowData.release(); acquire(sa->afterData);
        require(spinUntil([&] { return audit.returns == 1 && ca->snapshot().size() == 1 && cb->snapshot().size() == 1; }),
                "new results did not complete the batch");
        require(group->done() && audit.success && audit.results.size() == 2 && !a.holder().has_value() && !b.holder().has_value(),
                "completed batch did not release locks");
        require(&audit.results[0].device.get() == &a && &audit.results[1].device.get() == &b
                && audit.results[0].front() == ca->snapshot()[0] && audit.results[1].front() == cb->snapshot()[0],
                "awaiter results differ from the consumed frames");
        require(sa->stops == 0 && sb->stops == 0, "normal completion sent an unnecessary stop");
        const auto previous = audit.results[1].front();
        require(previous->settled(), "previous B frame must be complete");
        CoroContractAudit single;
        DeviceCoro restarted(single.run(std::make_unique<DeviceLock>("coro contracts"), {b}, {{previous, b}}));
        require(!restarted.done() && single.returns == 0 && sb->starts == 2, "completed B frame did not start a new run");
        sb->allowData.release(); acquire(sb->afterData);
        require(spinUntil([&] { return single.returns == 1 && cb->snapshot().size() == 2; })
                && restarted.done() && single.results.size() == 1 && single.results[0].front() == cb->snapshot().back()
                && single.results[0].front() != previous, "B did not deliver its new frame");

        CoroContractAudit pair;
        DeviceCoro mixed(pair.run(std::make_unique<DeviceLock>("coro contracts"), {a, b}, {{daqParams(), a}, {previous, b}}));
        require(!mixed.done() && sa->starts == 2 && sb->starts == 3, "mixed prototypes did not start both devices");
        sa->allowData.release(); acquire(sa->afterData);
        QCoreApplication::sendPostedEvents(&a, QEvent::MetaCall);
        require(!mixed.done() && pair.returns == 0, "previous B frame counted towards the new pair");
        sb->allowData.release(); acquire(sb->afterData);
        require(spinUntil([&] { return pair.returns == 1 && ca->snapshot().size() == 2 && cb->snapshot().size() == 3; })
                && mixed.done() && pair.results.size() == 2 && pair.results[0].front() == ca->snapshot().back()
                && pair.results[1].front() == cb->snapshot().back() && pair.results[1].front() != previous && pair.results[1].front() != single.results[0].front()
                && !a.holder() && !b.holder() && sa->stops == 0 && sb->stops == 0, "mixed batch lost its fresh results");
    }

    const std::array<std::shared_ptr<DAQCollector>, 2> invalid{nullptr, std::make_shared<SimCardCollector>(TestDaqKey{}, 1)};
    for (const auto &prototype : invalid)
    {
        auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
        sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
        int rejections = 0;
        RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
        require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen(); }),
                "prototype rejection open failed");
        QObject::connect(&b, &ProbeHandle::logMessage, &b, [&](const std::string &text) {
            if (text == "运行原型为空或与设备型号不匹配，未启动")
            {
                ++rejections;
                require(sa->starts == 1 && sa->stops == 0 && sb->starts == 0, "B must reject while A is running");
            }
        });
        CoroContractAudit audit;
        DeviceCoro rejected(audit.run(std::make_unique<DeviceLock>("coro contracts"), {a, b},
                                      {{daqParams(), a}, {prototype, b}}));
        QCoreApplication::processEvents(); // 临时等待器已析构，也让任何排队回报到达。
        require(rejections == 1 && rejected.done() && audit.returns == 1 && audit.results.empty(),
                "invalid prototype must reject the group exactly once");
        require(sa->starts == 1 && sa->stops == 1 && sb->starts == 0 && sb->stops == 0 && !a.holder() && !b.holder(),
                "wait destruction must send one stop to active A and none to idle B");
    }
    qInfo("PASS: request cancellation, batch completion order, new-result identity and ordered rollback on invalid prototypes");
}

void coroutineContracts()
{
    // 同一真实 Device/Handle 链：排队完成、析构取消后迟到完成、空名单不挂起。
    for (int mode = 0; mode < 3; ++mode)
    {
        auto state = std::make_shared<ProbeState>();
        state->waitData = state->repeatData = true;
        auto consumed = std::make_shared<ConsumeAudit>();
        RoutingDAQ card(consumed);
        require(card.open(ProbeParams{state}) && spinUntil([&] { return card.isOpen(); }), "coro fixture did not open");
        CoroContractAudit audit;
        RunAwaiter<DAQFamily>::Requests requests;
        if (mode != 2) requests.push_back({daqParams(1), card});
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(
            audit.run(std::make_unique<DeviceLock>("coro contracts"), {card}, std::move(requests))));
        if (mode == 2)
        {
            require(group->done() && audit.returns == 1 && !audit.success && state->starts == 0,
                    "empty batch did not return once without starting");
        }
        else
        {
            require(!group->done() && audit.returns == 0 && card.holder().has_value(), "accepted request did not suspend");
            std::shared_ptr<const DeviceLock> token = audit.requestLock.lock();
            require(token != nullptr, "accepted request lost its token");
            state->allowData.release();
            acquire(state->afterData); // 完成已从 worker 排队，GUI 尚未处理。
            require(audit.returns == 0, "completion bypassed the GUI queue");
            if (mode == 1)
            {
                group.reset();
                require(audit.returns == 1 && !audit.success && !card.holder().has_value(), "destructor cancellation did not finish");
            }
            require(spinUntil([&] { return audit.returns == 1 && consumed->snapshot().size() == 1; }),
                    "completion or consumption lost after cancellation");
            require(audit.success == (mode == 0), "queued completion changed cancellation result");
            if (group) require(group->done(), "completed coroutine did not reach final suspend");
            require(card.tryLock(token), "could not reinstall the completed wait token");
            card.releaseLock(token);
            card.releaseLock(token);
            require(!card.holder() && audit.returns == 1,
                    "repeated device release must never resume a completed wait");
        }
        group.reset();
        QCoreApplication::processEvents();
        require(!card.holder().has_value() && audit.returns == 1 && audit.requestLock.expired(),
                "coroutine destruction leaked a lock or resumed twice");
    }

    // 请求名单已移动后，第二台锁失败仍须归还第一台，不动原持有者。
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
    require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen(); }),
            "partial-lock fixture did not open");
    const auto owner = std::make_shared<DeviceLock>("original owner");
    require(b.tryLock(owner), "partial-lock fixture did not reserve B");
    CoroContractAudit audit;
    {
        DeviceCoro rejected(audit.run(std::make_unique<DeviceLock>("coro contracts"), {a, b}, {{daqParams(), a}, {daqParams(), b}}));
        require(rejected.done() && audit.requestLock.expired() && audit.returns == 0 && !a.holder().has_value()
                    && b.holder().has_value() && b.holder() == owner->holder() && sa->starts == 0 && sb->starts == 0,
                "moved request failed to roll back only its own partial locks");
    }
    b.releaseLock(owner);
    require(!b.holder().has_value(), "original owner failed to release B");
    qInfo("PASS: moved lock request, queued completion, destructor cancellation, late callbacks, empty batch, partial-lock rollback");
}

void rejectedRequestCleanup()
{
    using Wait = RunAwaiter<DAQFamily>;
    // 单个被他人占用的设备、先启动 A 再拒收 B、先拒收 B 因而不启动 A（首次下单前 B 已易主）。
    for (int mode = 0; mode < 3; ++mode)
    {
        auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
        sa->waitData = sb->waitData = true;
        sa->repeatData = sb->repeatData = true; // 关闭只唤醒退出，不产生意外完成帧。
        auto aa = std::make_shared<ConsumeAudit>(), ab = std::make_shared<ConsumeAudit>();
        RoutingDAQ a(aa), b(ab);
        require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen(); }),
                "rejected request fixture failed to open");
        const auto foreign = std::make_shared<DeviceLock>("other task");
        Wait::Requests requests;
        if (mode == 1) requests.push_back({daqParams(1), a});
        requests.push_back({daqParams(1), b});
        if (mode == 2) requests.push_back({daqParams(1), a});
        DeviceCoro::DeviceList lockDevices;
        for (const auto &request : requests) lockDevices.emplace_back(request.device.get().deviceView());
        RejectedRequestAudit audit;
        {
            const auto token = std::make_shared<DeviceLock>("rejected request");
            audit.beforeSubmit = [&] {
                require(b.holder() == token->holder() && b.lockMatches(token), "fixture did not reserve B");
                b.releaseLock(token);
                require(b.tryLock(foreign), "foreign owner could not occupy B");
            };
            DeviceCoro group(audit.run<DAQFamily>(token, std::move(lockDevices), std::move(requests)));
            require(group.done() && audit.returns == 1 && !audit.success,
                    "request rejection did not return failure exactly once");
            require(!a.holder().has_value() && b.holder() == foreign->holder(),
                    "request rejection retained locks");
        }
        b.releaseLock(foreign);
        QCoreApplication::processEvents();
        const int expectedA = mode == 1 ? 1 : 0;
        require(sa->starts == expectedA && sa->stops == expectedA && sb->starts == 0 && sb->stops == 0,
                "rejected request rollback did not stop exactly the started request");
        require(audit.returns == 1 && aa->snapshot().empty() && ab->snapshot().empty(),
                "request rejection resumed twice or consumed unfinished data");
    }

    // 云台族由真实 paramsFor 拒绝不合型号的参数（俯仰越出 0~90°）：造不出参数，也就到不了 begin。
    SimGimbalDevice gimbal{nullptr};
    require(!gimbal.paramsFor(PanTiltModel(0, -45), {}, SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault),
            "out-of-travel gimbal target produced parameters");

    // 拒收收尾必须出示原令牌，不能撤掉另一个持有者的在途任务。
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
    require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen(); }),
            "foreign lock fixture failed to open");
    auto owner = std::make_shared<DeviceLock>("original owner");
    int cancellations = 0;
    require(a.tryLock(owner) && a.begin(daqParams(1), [&](auto frame) {
        require(!frame, "foreign lock fixture unexpectedly completed");
        ++cancellations;
    }, owner), "foreign lock fixture failed to start");
    RejectedRequestAudit foreignAudit;
    {
        DeviceCoro rejected(foreignAudit.run<DAQFamily>(std::make_unique<DeviceLock>("other owner"), {b}, {{daqParams(), a}}));
        require(rejected.done() && foreignAudit.returns == 1 && !foreignAudit.success,
                "foreign lock request failed to return rejection");
    }
    require(a.holder().has_value() && a.holder() == owner->holder() && !b.holder().has_value()
                && sa->starts == 1 && sa->stops == 0 && cancellations == 0,
            "rejected request cleanup canceled another owner's request");
    a.stop(owner);
    a.releaseLock(owner);
    require(sa->stops == 1 && cancellations == 1 && !a.holder().has_value(),
            "original owner could not cancel its surviving request");
    qInfo("PASS: DAQ admission rejection, GMB parameter rejection, partial-start rollback, no unfinished consumption, foreign lock preserved");
}

void teardownSendFailures()
{
    enum class StopAt { WriteFailure, AfterClose, Destruction, AfterLoopExit };
    for (auto when : {StopAt::WriteFailure, StopAt::AfterClose, StopAt::Destruction, StopAt::AfterLoopExit})
    {
        auto state = std::make_shared<ProbeState>();
        state->waitData = true;
        state->allowCallback.release();
        auto device = std::make_unique<ProbeDevice>(state);
        QObject logReceiver;
        QStringList logs;
        auto *source = &device->device();
        require(source != nullptr, "teardown probe log source missing");
        QObject::connect(source, &ProbeHandle::logMessage, &logReceiver,
                         [&](const std::string &utf8Message) { const QString message = QString::fromUtf8(utf8Message.data(), qsizetype(utf8Message.size())); logs.push_back(message); });
        require(device->device().open(ProbeParams{state}) && spinUntil([&] { return device->device().isOpen(); }), "teardown probe open failed");
        int canceled = 0;
        const auto done = [&](auto frame) { require(!frame, "failed stop returned a completed frame"); ++canceled; };
        const ProbeRequest request{{{'s', 't', 'o', 'p'}}};
        require(device->device().start(std::make_shared<const ProbeCollector>(request), done, {}), "teardown probe start failed");
        logs.clear();
        if (when == StopAt::WriteFailure) state->sendSucceeds = false;
        if (when == StopAt::AfterClose) source->close();
        if (when == StopAt::AfterLoopExit) {
            // 收包自然结束，未触发主动关闭通知，运行单仍待撤销。
            state->allowData.release();
            state->allowLoop.release();
            require(source->wait(5000) && !source->isOpen() && canceled == 0, "expected a pending run with no connection");
        }
        if (when == StopAt::Destruction) device.reset();
        else
        {
            device->device().stop({});
            device->device().stop({});
        }
        const auto checkFailures = [&] {
            require(logs.count(QStringLiteral("测试传输发送失败")) == (when == StopAt::WriteFailure ? 1 : 0)
                    && logs.count(QStringLiteral("设备未连接，无法发送数据")) == (when == StopAt::AfterLoopExit ? 1 : 0),
                    "transport must report each failed stop once");
        };
        checkFailures();
        require(canceled == 1 && state->stops == (when == StopAt::AfterLoopExit ? 0 : 1),
                "stop skipped cancellation or repeated a write");
        if (device) device.reset();
        QCoreApplication::processEvents();
        checkFailures();
        require(canceled == 1, "disconnect or destruction canceled twice");
    }
}

void synchronousConnectionCleanup(bool oldHasRun, bool replaceConnection)
{
    auto audit = std::make_shared<TimedAudit>();
    int oldCanceled = 0, newCanceled = 0, oldRang = 0, newRang = 0;
    TimedCore device(audit);
    const auto openWithoutEvents = [&] {
        auto transport = std::make_shared<ProbeState>();
        transport->waitData = true;
        transport->repeatData = true; // close 唤醒后直接退出，不交付测试数据。
        require(device.open(ProbeParams{transport}), "queued-cleanup open rejected");
        acquire(transport->loopEntered);
        require(device.isOpen(), "connection not published before loop");
        return transport;
    };
    openWithoutEvents();
    QCoreApplication::sendPostedEvents(&device, QEvent::MetaCall);
    auto oldLock = std::make_shared<DeviceLock>("old task");
    oldLock->arm([&] { ++oldRang; });
    require(device.tryLock(oldLock), "old task lock rejected");
    if (oldHasRun)
        require(device.start(timedPrototype(NoWatchdogMs), [&](auto frame) {
            require(!frame && QThread::currentThread() == device.thread(), "close result not canceled on owner thread");
            ++oldCanceled;
        }, oldLock), "old task rejected");
    if (replaceConnection)
        openWithoutEvents(); // 参数变化直接重连，占用不能阻止这条强制通道。
    else
        device.close();
    require(device.isOpen() == replaceConnection && !device.holder().has_value()
            && oldCanceled == (oldHasRun ? 1 : 0) && oldRang == 1,
            "connection change did not synchronously clean old run and lock");
    QSignalSpy status(&device, &TimedCore::lockChanged);
    QCoreApplication::sendPostedEvents(&device, QEvent::MetaCall);
    require(!device.holder().has_value() && oldCanceled == (oldHasRun ? 1 : 0) && oldRang == 1,
            "queued connection phase changed already settled old run");
    require(status.count() == 0, "connection completion must not pretend to change the lock");
    const auto next = openWithoutEvents();
    QCoreApplication::sendPostedEvents(&device, QEvent::MetaCall); // 正常用法：先处理完连接变化，再下单。
    auto newLock = std::make_shared<DeviceLock>("new task");
    newLock->arm([&] { ++newRang; });
    require(device.tryLock(newLock), "new task lock rejected after queued cleanup");
    require(device.start(timedPrototype(30), [&](auto frame) {
        require(!frame, "unfinished new task unexpectedly completed");
        ++newCanceled;
    }, newLock), "new task rejected after queued cleanup");
    require(next->starts == 1 && newCanceled == 0, "new task did not start");
    require(spinUntil([&] { return next->starts >= 2; }), "new watchdog did not retry after normal reconnect");
    require(newCanceled == 0 && newRang == 0 && audit->snapshot().empty(), "unfinished new task canceled or consumed");
    device.close();
    device.close();
    QCoreApplication::sendPostedEvents(&device, QEvent::MetaCall);
    require(newCanceled == 1 && newRang == 1 && !device.holder().has_value(), "repeated close did not cancel exactly once");
}

void reconnectBeforeQueuedConnection(bool timedNext)
{
    // AboutToRelease 已同步处理；排队的旧 Released 不得撤销新单。
    auto audit = std::make_shared<TimedAudit>();
    int canceled = 0, rang = 0;
    TimedCore device(audit);
    const auto openWithoutEvents = [&] {
        auto transport = std::make_shared<ProbeState>();
        transport->waitData = transport->repeatData = true;
        require(device.open(ProbeParams{transport}), "late-disconnect open rejected");
        acquire(transport->loopEntered);
        return transport;
    };
    openWithoutEvents();
    QCoreApplication::sendPostedEvents(&device, QEvent::MetaCall);
    device.close();
    const auto next = openWithoutEvents();
    auto lock = std::make_shared<DeviceLock>("new task before old notification");
    lock->arm([&] { ++rang; });
    require(device.tryLock(lock), "new connection not admitted before old notification");
    require(device.start(timedPrototype(timedNext ? 30 : NoWatchdogMs), [&](auto frame) {
        require(!frame, "unfinished task unexpectedly completed");
        ++canceled;
    }, lock), "late-disconnect new task rejected");
    require(next->starts == 1 && canceled == 0, "new task did not precede old notification");
    QCoreApplication::sendPostedEvents(&device, QEvent::MetaCall);
    require(device.isOpen() && device.holder().has_value() && canceled == 0 && rang == 0 && next->stops == 0,
            "old status notification canceled new task");
    QTest::qWait(60);
    require((timedNext ? next->starts >= 2 : next->starts == 1) && canceled == 0 && audit->snapshot().empty(),
            "new watchdog or task was disturbed by old status notification");
    device.close();
    require(canceled == 1 && rang == 1 && next->stops == 1, "new task did not close exactly once");
}

void manualSendFailures()
{
    QStringList serialLogs;
    CallbackHandle<PelcoDHandle> serial([](const QByteArray &, const RxTime) {});
    QObject::connect(&serial, &PelcoDHandle::logMessage, &serial,
                     [&](const std::string &utf8Message) { const QString message = QString::fromUtf8(utf8Message.data(), qsizetype(utf8Message.size())); serialLogs.push_back(message); });
    require(!serial.send(sendBytes(QByteArray("bad"))) && serialLogs.size() == 1
            && serialLogs.front().contains(QStringLiteral("指令长度错误")),
            "serial malformed command did not report its own failure");
    require(!serial.send(sendBytes(SqafVocab::buildQueryPan())) && serialLogs.size() == 2
            && serialLogs.back().contains(QStringLiteral("设备未连接")),
            "serial connection failure was missing or duplicated");

    QStringList simulatedLogs;
    SimGimbalDevice gimbal{nullptr};
    auto *source = &gimbal;
    require(source != nullptr, "virtual command log source missing");
    QObject::connect(source, &SimGimbalHandle::logMessage, &gimbal,
                     [&](const std::string &utf8Message) { const QString message = QString::fromUtf8(utf8Message.data(), qsizetype(utf8Message.size())); simulatedLogs.push_back(message); });
    const auto denied = QStringLiteral("设备未连接或正被占用，指令未下发");
    require(!gimbal.issueStop() && simulatedLogs == QStringList{denied}, "offline manual stop bypassed send admission");
    std::atomic<bool> ready{false}, readyWasOpen{false};
    QObject::connect(source, &SimGimbalHandle::connectionChanged, &gimbal, [&](const HandleCore::ResourcePhase phase) {
        if (phase != HandleCore::ResourcePhase::Acquired) return;
        readyWasOpen = source->isOpen(); // 直接在发射点核查，不让主线程排队掩盖通知过早。
        ready = true;
    }, Qt::DirectConnection);
    gimbal.open();
    require(spinUntil([&] { return ready.load(); }) && readyWasOpen, "connection was announced before publication");
    const auto owner = std::make_shared<DeviceLock>("send probe");
    require(gimbal.tryLock(owner), "send admission lock failed");
    simulatedLogs.clear();
    require(!gimbal.issueGoTo(10, 20, 0, 0) && simulatedLogs == QStringList{denied}, "position bypassed a foreign lock");
    require(!gimbal.issueStop() && simulatedLogs == QStringList{denied, denied}, "stop bypassed a foreign lock");
    gimbal.releaseLock(owner);
    simulatedLogs.clear();
    require(!source->SimGimbalHandle::send(sendBytes(QByteArray("bad"))) && simulatedLogs.size() == 1
            && simulatedLogs.front().contains(QStringLiteral("指令格式错误")),
            "virtual malformed command did not report its own failure");
    require(gimbal.issueGoTo(10, 20, 0, 0) && gimbal.issueStop() && simulatedLogs.size() == 1,
            "successful lower command emitted a success log or failed after rejection");
    gimbal.close();
}

void lockHolderOwnership()
{
    static_assert(!std::is_default_constructible_v<DeviceLock>);
    static_assert(!std::is_copy_constructible_v<DeviceLock> && !std::is_copy_assignable_v<DeviceLock>);
    static_assert(!std::is_move_constructible_v<DeviceLock> && !std::is_move_assignable_v<DeviceLock>);
    static_assert(std::is_copy_constructible_v<std::shared_ptr<DeviceLock>>
                  && std::is_move_constructible_v<std::shared_ptr<DeviceLock>>);
    static_assert(std::same_as<decltype(std::declval<const DeviceLock &>().holder()), std::string>);
    SimGimbalDevice a{nullptr}, b{nullptr};
    require(a.open()
                && b.open()
                && spinUntil([&] { return a.isOpen() && b.isOpen(); }), "holder fixture failed to open");
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQml
        QtObject {
            required property QtObject source
            function holderState() {
                const value = source.holder
                return value === undefined ? "free"
                    : (typeof value === "string" ? "held:" + value : "wrong-type")
            }
        }
    )", QUrl());
    std::unique_ptr<QObject> panel(component.createWithInitialProperties({
        {"source", QVariant::fromValue(static_cast<QObject *>(&a))}}));
    require(panel != nullptr, "QML holder probe failed to instantiate");
    const auto qmlHolder = [&] {
        QVariant value;
        require(QMetaObject::invokeMethod(panel.get(), "holderState", Q_RETURN_ARG(QVariant, value)),
                "QML holder probe failed to read property");
        return value.toString();
    };
    require(qmlHolder() == QStringLiteral("free"), "unlocked holder was not undefined in QML");
    std::string name = "共享任务·风场";
    auto owner = std::make_shared<DeviceLock>(name);
    name = "edited UI draft";
    int rings = 0;
    owner->arm([&] { ++rings; });
    require(a.tryLock(owner) && b.tryLock(owner)
                && a.holder() == "共享任务·风场" && b.holder() == a.holder()
                && a.holder().has_value() && b.holder().has_value()
                && a.property("holder").toString() == QString::fromStdString(owner->holder()),
            "devices did not expose the holder captured by their shared token");
    require(qmlHolder() == QStringLiteral("held:共享任务·风场"), "UTF-8 holder changed at QML boundary");
    const auto other = std::make_shared<DeviceLock>("other task");
    require(!b.tryLock(other) && !b.tryLock({}), "foreign or empty token replaced an occupied lock");
    b.releaseLock(other);
    require(b.holder() == owner->holder(), "rejected operation changed the token holder");

    const std::weak_ptr<const DeviceLock> observed = owner;
    owner.reset(); // 两台设备继续共同持有名称及令牌。
    auto held = observed.lock();
    require(held != nullptr, "devices failed to retain their token");
    int releases = 0;
    const auto connection = QObject::connect(&a, &SimGimbalDevice::lockChanged, &a, [&](HandleCore::ResourcePhase phase) {
        if (phase == HandleCore::ResourcePhase::Released) {
            ++releases;
            require(qmlHolder() == QStringLiteral("free") && rings == 0, "Released must expose the free holder before the bell");
        }
    });
    a.releaseLock(held);
    a.releaseLock(held); // 已空的槽不会再发 Released 或响铃。
    QObject::disconnect(connection);
    require(!a.holder().has_value() && b.holder() == held->holder() && releases == 1 && rings == 1,
            "returning the first slot must notify and preserve the second device's holder");
    require(a.tryLock({}) && !a.holder().has_value(), "empty token created occupancy");
    require(qmlHolder() == QStringLiteral("free"), "released holder remained visible in QML");
    const auto unnamed = std::make_shared<DeviceLock>(std::string{});
    require(a.tryLock(unnamed) && a.holder().has_value() && a.holder()->empty()
                && qmlHolder() == QStringLiteral("held:"), "empty holder name was confused with an unlocked device");
    a.releaseLock(unnamed);
    require(qmlHolder() == QStringLiteral("free"), "unnamed lock release did not clear QML holder");
    b.close();
    QCoreApplication::sendPostedEvents(&b, QEvent::MetaCall);
    require(rings == 2, "closing the second device must notify the same callback again");
    require(!b.holder().has_value() && held->holder() == "共享任务·风场",
            "closing a device changed the surviving token's holder");
    held.reset();
    require(observed.expired(), "token survived its final owning share");
    a.close();
    qInfo("PASS: holder belongs to shared lock, immutable name, partial release and final lifetime");
}

void mountingLockChecks()
{
    SimGimbalDevice gimbal{nullptr};
    GMBFamily &family = gimbal;
    const DeviceBase &device = gimbal;
    const auto owner = std::make_shared<DeviceLock>("mounting test");
    const auto other = std::make_shared<DeviceLock>("other task");
    int changed = 0;
    QStringList mountingLogs;
    auto *logSource = &gimbal;
    QObject::connect(logSource, &SimGimbalHandle::logMessage, &gimbal, [&](const std::string &utf8Message) { const QString message = QString::fromUtf8(utf8Message.data(), qsizetype(utf8Message.size()));
        if (message.contains(QStringLiteral("安装标定"))) mountingLogs.push_back(message);
    });
    QObject::connect(&gimbal, &SimGimbalDevice::mountingChanged, &gimbal, [&] { ++changed; });

    require(device.lockMatches({}) && !device.canEngage({}), "offline lock levels conflated");
    require(family.setMounting(WorldModel(10, 0), {}) && changed == 1, "offline mounting rejected");
    gimbal.open();
    require(spinUntil([&] { return gimbal.isOpen(); }) && device.canEngage({}), "connected device cannot engage");
    require(gimbal.tryLock(owner), "mounting owner failed to lock");
    require(device.lockMatches(owner) && device.canEngage(owner)
            && !device.lockMatches(other) && !device.canEngage(other)
            && !device.lockMatches({}) && !device.canEngage({}), "lock identity predicates disagree");
    require(!family.setMounting(WorldModel(20, 0), {}) && !family.setMounting(WorldModel(20, 0), other)
            && family.mounting().azimuth() == 10 && changed == 1, "unauthorized mounting changed state");
    require(mountingLogs == QStringList{QStringLiteral("设备正被占用，安装标定未写入"),
                                       QStringLiteral("设备正被占用，安装标定未写入")},
            "family mounting rejection did not log exactly once per attempt");
    require(family.setMounting(WorldModel(30, 0), owner) && family.mounting().azimuth() == 30 && changed == 2,
            "owner mounting rejected");
    gimbal.releaseLock(owner);
    require(device.lockMatches({}) && device.canEngage({})
            && family.setMounting(WorldModel(40, 0), {}) && changed == 3, "mounting remained locked after release");
    require(mountingLogs.size() == 2, "C++ mounting success unexpectedly emitted a UI operation log");
    gimbal.close();
    require(spinUntil([&] { return !gimbal.isOpen(); }) && device.lockMatches({}) && !device.canEngage({}),
            "disconnect changed the lock-only rule");
    qInfo("PASS: shared lockMatches/canEngage, offline mounting, owner/foreign/empty token checks");
}

// 三个固定任务页共享候选设备，各自拥有设置/运行/日志；设备锁仍负责互斥。
void taskPageIsolation()
{
    SimGimbalDevice gimbal{nullptr};
    auto state = std::make_shared<ProbeState>(); state->waitData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    RoutingDAQ card(audit);
    FixedTask fixed(nullptr); CycleTask cycle(nullptr); SnakeTask snake(nullptr);
    const std::array<TaskBase *, 3> pages{&fixed, &cycle, &snake};
    for (auto *page : pages)
    {
        page->addGimbal(&gimbal);
        page->addCard(&card);
    }
    require(static_cast<TaskBase *>(&fixed) != &cycle && static_cast<TaskBase *>(&cycle) != &snake,
            "task pages share a runtime/log source");
    require(fixed.metaObject()->indexOfProperty("save") == -1
            && cycle.metaObject()->indexOfProperty("settle") == -1 && snake.metaObject()->indexOfProperty("accum") == -1
            && cycle.metaObject()->indexOfProperty("azimuths") == -1 && snake.metaObject()->indexOfProperty("elevation") == -1,
            "task page settings leaked to another page");
    gimbal.open();
    require(card.open(ProbeParams{state}) && spinUntil([&] { return card.isOpen() && gimbal.isOpen(); }), "page devices not connected");
    for (auto *owner : pages)
    {
        ObservedRun ownerProgress(*owner);
        owner->start(&gimbal, {&card}, QList<double>(owner->beamCount(), 0.0), 0.0, 1, 2, false, {}, 0, 0);
        require(ownerProgress.latest.running() && gimbal.holder() == owner->displayName().toStdString() && card.holder() == owner->displayName().toStdString(),
                "page did not start with its own lock identity");
        for (auto *peer : pages)
        {
            if (peer == owner) continue;
            ObservedRun peerProgress(*peer);
            peer->start(&gimbal, {&card}, QList<double>(peer->beamCount(), 0.0), 0.0, 1, 2, false, {}, 0, 0);
            require(!peerProgress.latest.running() && ownerProgress.latest.running(), "page conflict disrupted existing task");
            peer->stop();
            require(ownerProgress.latest.running(), "stopping an idle page canceled another page");
        }
        owner->stop();
        require(!ownerProgress.latest.running() && !card.holder().has_value() && !gimbal.holder().has_value(), "page stop did not release devices");
        require(owner->start(&gimbal, {&card}, QList<double>(owner->beamCount(), 0.0), 0.0, 1, 2, false, {}, 0, 0),
                "page restart for device cancellation failed");
        // 上一轮结束刷新仍在队列里。只分派该任务的排队调用，逐条检查实际发出的状态。
        const auto restartedAt = ownerProgress.latest.startedAt;
        QSignalSpy refreshed(owner, &TaskBase::runChanged);
        QCoreApplication::sendPostedEvents(owner, QEvent::MetaCall);
        require(!refreshed.empty(), "previous completion did not refresh after restart");
        for (const auto &args : refreshed)
        {
            const auto reported = args.at(0).value<TaskRunState>();
            require(reported.phase == TaskRunState::Phase::Moving && reported.currentBeam == 0
                    && restartedAt && reported.startedAt == restartedAt,
                    "queued completion published the previous run after restart");
        }
        QSignalSpy finished(owner, &TaskBase::runChanged);
        card.close();
        require(spinUntil([&] { return !finished.empty() && !ownerProgress.latest.running(); })
                && ownerProgress.latest.phaseText() == QStringLiteral("空闲") && ownerProgress.latest.currentBeam == -1
                && ownerProgress.latest.delivered == 0 && ownerProgress.latest.scopeText == QStringLiteral("—")
                && ownerProgress.latest.sinceText() == QStringLiteral("—"),
                "coroutine cancellation did not notify the task UI without device status forwarding");
        require(card.open(ProbeParams{state}) && spinUntil([&] { return card.isOpen(); }),
                "page cancellation fixture did not reopen");
    }
}

// 最后一束超行程也必须在任何设备发令前拒绝，不得先采前面的有效束。
void taskPreflight()
{
    SimGimbalDevice gimbal{nullptr};
    auto receive = std::make_shared<ProbeState>(); receive->waitData = true;
    RoutingDAQ card(std::make_shared<ConsumeAudit>());
    FixedTask fixed(nullptr); CycleTask cycle(nullptr); SnakeTask snake(nullptr);
    require(gimbal.setMounting(WorldModel(0, 45), {}), "preflight mounting setup failed");
    require(gimbal.paramsFor(gimbal.gimbalOf(WorldModel(180, 10)), std::chrono::seconds(2), 30.0, 20.0)
            && !gimbal.paramsFor(gimbal.gimbalOf(WorldModel(0, 10)), std::chrono::seconds(2), 30.0, 20.0),
            "preflight fixture does not straddle physical travel");
    gimbal.open();
    require(card.open(ProbeParams{receive}) && spinUntil([&] { return gimbal.isOpen() && card.isOpen(); }), "preflight devices offline");
    // 已获锁的任务也可在首次挂起前正常完成。帧内按值锁的最后一份随清槽释放。
    struct ImmediateTask final : TaskBase {
        QString displayName() const override { return QStringLiteral("同步任务"); }
        QString subtitle() const override { return {}; }
        int beamCount() const noexcept override { return 1; }
        std::weak_ptr<DeviceLock> frameLock;
        int completions = 0;
        DeviceCoro run(std::shared_ptr<DeviceLock> lock, DeviceCoro::DeviceList, GMBFamily &, Cards,
                       std::vector<Target>, std::optional<std::filesystem::path>) override
        {
            if (!lock) co_return;
            frameLock = lock;
            ++completions;
            co_return;
        }
    } immediate;
    immediate.addGimbal(&gimbal);
    immediate.addCard(&card);
    ObservedRun immediateProgress(immediate);
    QSignalSpy immediateLogs(&immediate, &TaskBase::logMessage);
    for (int attempt = 1; attempt <= 2; ++attempt) {
        require(!immediate.start(&gimbal, {&card}, {180.0}, 10.0, 1, 2, false, {}, 0, 0)
                && immediate.completions == attempt && immediate.frameLock.expired()
                && !immediate.running() && !immediateProgress.latest.running() && immediateLogs.empty()
                && !gimbal.holder() && !card.holder(), "synchronous completion retained its frame or reported failure");
    }

    for (TaskBase *task : std::array<TaskBase *, 3>{&fixed, &cycle, &snake})
    {
        task->addGimbal(&gimbal); task->addCard(&card);
        ObservedRun progress(*task);
        SimGimbalDevice unknownMount(nullptr);
        RoutingDAQ unknownCard(std::make_shared<ConsumeAudit>());
        static_assert(!std::is_convertible_v<QObject *, GMBFamily *>);
        static_assert(!std::is_convertible_v<DAQFamily *, GMBFamily *>);
        static_assert(!std::is_convertible_v<GMBFamily *, DAQFamily *>);
        const QList<double> valid(task->beamCount(), 180.0);
        // 云台族基不是 QObject：任务以设备对象入参，在 C++ 内交叉转换验族。
        const auto attempt = [&](QObject *mount, QList<QObject *> cards, int hold, bool save, QUrl folder) {
            return task->start(mount, cards, valid, 10.0, 1, hold, save, folder, 0, 0);
        };
        require(!attempt(nullptr, {&card}, 2, false, {}) && !attempt(&unknownMount, {&card}, 2, false, {}),
                "unregistered gimbal accepted");
        require(!attempt(&card, {&card}, 2, false, {}) && !task->addGimbal(&card), "non-gimbal object accepted as gimbal");
        require(!attempt(&gimbal, {}, 2, false, {}) && !attempt(&gimbal, {&unknownCard}, 2, false, {})
                && !attempt(&gimbal, {&card, &card}, 2, false, {}),
                "empty, unknown or duplicate card request accepted");
        require(!attempt(&gimbal, {&card}, 1, false, {}) && !attempt(&gimbal, {&card}, 601, false, {})
                && !attempt(&gimbal, {&card}, 2, true, {})
                && !attempt(&gimbal, {&card}, 2, true, QUrl("https://invalid.example/")),
                "invalid hold or save path accepted");
        require(!gimbal.holder().has_value() && !card.holder().has_value() && receive->starts == 0,
                "rejected launch acquired devices or issued acquisition");
        QList<double> world(task->beamCount(), 180.0);
        world.back() = 0.0;
        require(!task->start(&gimbal, {&card}, world, 10.0, 1, 2, false, {}, 0, 0) && !progress.latest.running() && !gimbal.holder().has_value() && !card.holder().has_value(),
                "out-of-travel task was not rejected before running");
        require(receive->starts == 0, "preflight dispatched acquisition before checking all beams");
        require(!task->start(&gimbal, {&card}, {}, 10.0, 1, 2, false, {}, 0, 0) && !task->start(&gimbal, {&card}, world, std::numeric_limits<double>::quiet_NaN(), 1, 2, false, {}, 0, 0),
                "malformed world angle request was accepted");
    }
    qInfo("PASS: every coroutine preflights all world targets and releases locks on rejection");
}

// 经族基指针销毁具体任务，移动/采集两种挂起点都必须在成员拆除前退回并放锁。
template<class Task>
void taskDestruction(bool acquiring)
{
    SimGimbalDevice gimbal{nullptr};
    auto receive = std::make_shared<ProbeState>(); receive->waitData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    RoutingDAQ card(audit);
    auto concrete = std::make_unique<Task>(nullptr);
    concrete->addGimbal(&gimbal); concrete->addCard(&card);
    std::unique_ptr<TaskBase> task = std::move(concrete);
    ObservedRun progress(*task);
    gimbal.open();
    require(card.open(ProbeParams{receive}) && spinUntil([&] { return card.isOpen() && gimbal.isOpen(); }),
            "destruction test devices not connected");
    require(task->start(&gimbal, {&card}, QList<double>(task->beamCount(), 0.0), 0.0, 1, 2, false, {}, 0, 0) && progress.latest.running(), "destruction test did not start");
    if (acquiring)
        require(spinUntil([&] { return receive->starts == 1; }), "destruction test did not reach acquisition");
    QPointer<TaskBase> weak(task.get());
    task.reset();
    require(weak.isNull() && !card.holder().has_value() && !gimbal.holder().has_value() && audit->snapshot().empty(),
            "concrete task destruction left a wait/lock or consumed incomplete data");
    QCoreApplication::processEvents();
}

// 真实 TaskBase 在开采前写入位形/目录；消费回调中取消任务仍不能撤销已提交帧。
void acquisitionTaskContext()
{
    SimGimbalDevice gimbal{nullptr};
    auto receive = std::make_shared<ProbeState>(); receive->waitData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    RoutingDAQ card(audit);
    FixedTask task(nullptr);
    ObservedRun progress(task);
    require(!progress.latest.startedAt && progress.latest.sinceText() == QStringLiteral("—"), "idle task reports a start time");
    task.addGimbal(&gimbal); task.addCard(&card);
    card.setObjectName("RoutingCard");
    gimbal.open();
    require(card.open(ProbeParams{receive}) && spinUntil([&] { return card.isOpen() && gimbal.isOpen(); }), "task devices not connected");
    QObject::connect(&card, &RoutingDAQ::submitted, &task, [&](const auto &) { task.stop(); });
    require(task.start(&gimbal, {&card}, {0.0}, 0.0, 1, 2, true, QUrl::fromLocalFile(QDir::currentPath()), 0, 0), "real TaskBase rejected valid plan");
    require(spinUntil([&] { return receive->starts == 1; }), "real TaskBase did not reach acquisition");
    const auto sessionStart = progress.latest.startedAt;
    receive->allowData.release(); acquire(receive->afterData);
    require(spinUntil([&] { return !progress.latest.running() && audit->snapshot().size() == 1; }), "task stop lost completed frame");
    const auto frame = audit->snapshot().front();
    require(frame->runtime.pose && frame->runtime.saveRoot && !frame->runtime.sync
            && sessionStart && frame->runtime.sessionDir == AcqSaver::sessionDir("RoutingCard", *sessionStart),
            "TaskBase did not snapshot consume context before acquisition");
}

// 经过真实虚拟云台、TaskBase、双卡等待器和 onConsume；每束由测试决定何时交付。
// 使用真实驻留时间，保证 sessionDir 的秒级时间戳能观察到端点切换。
template<class Task>
void taskSequence(const std::vector<int> &expected, const std::vector<bool> &syncs)
{
    SimGimbalDevice gimbal{nullptr};
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    auto aa = std::make_shared<ConsumeAudit>(), ab = std::make_shared<ConsumeAudit>();
    RoutingDAQ a(aa), b(ab);
    Task task(nullptr), contender(nullptr);
    a.setObjectName("A"); b.setObjectName("B");
    std::vector<int> moved, acquired, delivered;
    TaskRunState latest;
    ObservedRun other(contender);
    QObject receiver;
    QObject::connect(&task, &TaskBase::runChanged, &receiver, [&](const TaskRunState &state) {
        const bool sameStep = state.phase == latest.phase && state.currentBeam == latest.currentBeam
            && state.delivered == latest.delivered;
        latest = state;
        if (sameStep) return;
        if (state.phase == TaskRunState::Phase::Moving) moved.push_back(state.currentBeam);
        if (state.phase == TaskRunState::Phase::Acquiring)
        {
            acquired.push_back(state.currentBeam);
            delivered.push_back(state.delivered);
        }
    });
    gimbal.open();
    require(a.open(ProbeParams{sa}) && b.open(ProbeParams{sb}) && spinUntil([&] { return a.isOpen() && b.isOpen() && gimbal.isOpen(); }),
            "sequence devices not connected");
    for (Task *item : {&task, &contender})
    {
        item->addGimbal(&gimbal); item->addCard(&a); item->addCard(&b);
    }
    bool save = true;
    int accum = 7;
    QUrl folder = QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("任务 快照+#%/首轮")));
    const auto originalFolder = folder.toLocalFile();
    QList<QObject *> selected{&a, &b};
    require(gimbal.setMounting(WorldModel(30, 0), {}), "sequence mounting setup failed");
    QList<double> worldAzimuths;
    for (int i = 0; i < task.beamCount(); ++i) worldAzimuths << 30.0 + i;
    double worldElevation = 0.0;
    const auto start = [&] { return task.start(&gimbal, selected, worldAzimuths, worldElevation, accum, 2, save, folder, 30, 20); };
    require(start() && a.holder().has_value(), "sequence start failed");
    std::vector<std::string> contenderLogs;
    const auto logConnection = QObject::connect(&contender, &TaskBase::logMessage, &contender,
        [&](const std::string &message) { contenderLogs.push_back(message); });
    require(!contender.start(&gimbal, {&a, &b}, worldAzimuths, worldElevation, 1, 2, false, {}, 30, 20) && !other.latest.running(), "competing task acquired occupied devices");
    QObject::disconnect(logConnection);
    require(contenderLogs.empty(),
            "competing task emitted a log after synchronous lock failure");
    require(latest.running() && a.holder().has_value(), "rejected contender disrupted running task");
    // 运行期间修改下次参数，当前协程仍须沿开始时的计划/保存快照采集。
    worldAzimuths[0] = 47.0;
    worldElevation = 5.0;
    save = false;
    accum = 11;
    folder = QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("任务 快照+#%/下轮")));
    selected = {&b};
    const auto localSecond = [](RxTime at) {
        return std::chrono::current_zone()->to_local(std::chrono::floor<std::chrono::seconds>(at));
    };
    require(latest.startedAt.has_value(), "running task lacks a start time");
    require(latest.sinceText().toStdString() == std::format("{:%F %T}", localSecond(*latest.startedAt)),
            "displayed task start time differs");
    std::string session = std::format("{:%Y%m%d_%H%M%S}", localSecond(*latest.startedAt));
    std::string nextSessionMin, nextSessionMax;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        const int count = static_cast<int>(i) + 1;
        require(spinUntil([&] { return sa->starts == count && sb->starts == count; }), "sequence did not acquire next beam");
        require(acquired.size() == i + 1 && acquired.back() == expected[i] && delivered.back() == count - 1,
                "beam sequence or successful delivery count differs");
        sa->allowData.release(); acquire(sa->afterData);
        require(spinUntil([&] { return aa->snapshot().size() == i + 1; }), "completed A was not consumed");
        require(ab->snapshot().size() == i && acquired.size() == i + 1 && latest.running(),
                "task advanced before all cards completed");
        const auto frameA = aa->snapshot().back();
        require(frameA->runtime.pose && frameA->runtime.saveRoot
                && frameA->runtime.sync == syncs[i] && frameA->accumSec == 7
                && QDir(*frameA->runtime.saveRoot).absolutePath() == originalFolder, "A lost launch snapshot context");
        require(std::ranges::max(PanTiltModel::axisDistances(gimbal.gimbalOf(*frameA->runtime.pose),
                                      PanTiltModel(expected[i], 0))) < 0.1, "wrong beam pose in consumed frame");
        const auto &sessionA = frameA->runtime.sessionDir;
        require(sessionA.starts_with("A_"), "A session did not retain its device tag");
        const auto currentSession = sessionA.substr(2);
        if (i != 0 && syncs[i - 1])
        {
            require(currentSession != session && currentSession >= nextSessionMin && currentSession <= nextSessionMax,
                    "session did not change at completed endpoint");
            session = currentSession;
        }
        else require(currentSession == session, "session changed before endpoint group completed");
        nextSessionMin = std::format("{:%Y%m%d_%H%M%S}", localSecond(std::chrono::system_clock::now()));
        sb->allowData.release(); acquire(sb->afterData);
        require(spinUntil([&] {
            return ab->snapshot().size() == i + 1
                && (std::is_same_v<Task, FixedTask> ? acquired.size() == i + 2 : moved.size() == i + 2);
        }), "task did not advance after whole group completed");
        nextSessionMax = std::format("{:%Y%m%d_%H%M%S}", localSecond(std::chrono::system_clock::now()));
        const auto frameB = ab->snapshot().back();
        require(frameB->runtime.sync == syncs[i] && frameB->runtime.sessionDir == "B_" + session,
                "cards disagree about sync or session");
    }
    if (std::is_same_v<Task, FixedTask>)
        require(moved == std::vector<int>{0}, "fixed task moved more than once");
    else
        require(std::equal(expected.begin(), expected.end(), moved.begin()), "move order differs from acquisition order");
    // 定点此时在等下一次采集，另外两种在移动；停止不得提交未完成的下一束。
    task.stop();
    require(!latest.running() && !a.holder().has_value() && b.holder() == std::nullopt && gimbal.holder() == std::nullopt,
            "stop did not cancel current wait and release every lock");
    const auto completed = expected.size();
    require(aa->snapshot().size() == completed && ab->snapshot().size() == completed, "stop consumed unfinished beam");

    // 同一对象重启必须重新从 0 开始，初始 0 不同步；A 已完成但 GUI 未收报时取消/失败仍需消费。
    moved.clear(); acquired.clear(); delivered.clear();
    worldAzimuths[0] = 30.0;
    worldElevation = 0.0;
    save = true;
    selected = {&a, &b};
    const int startsA = sa->starts, startsB = sb->starts;
    require(start(), "restart after stop failed");
    require(spinUntil([&] { return sa->starts == startsA + 1 && sb->starts == startsB + 1; }), "restart did not acquire");
    require(moved == std::vector<int>{0} && acquired == std::vector<int>{0} && delivered == std::vector<int>{0},
            "restart retained traversal state");
    sa->allowData.release(); acquire(sa->afterData);
    if (std::is_same_v<Task, CycleTask>)
        b.close(); // 断开 B：整组失败，但 A 已完成。
    else
        task.stop();
    require(spinUntil([&] { return !latest.running() && aa->snapshot().size() == completed + 1; }),
            "cancel/failure lost completed A");
    require(aa->snapshot().back()->accumSec == 11 && aa->snapshot().back()->runtime.saveRoot
            && QDir(*aa->snapshot().back()->runtime.saveRoot).absolutePath() == folder.toLocalFile(),
            "restart did not adopt the new accumulation and folder snapshot");
    require(!aa->snapshot().back()->runtime.sync && ab->snapshot().size() == completed,
            "restart initial beam synced or unfinished B was consumed");
    require(a.holder() == std::nullopt && b.holder() == std::nullopt && gimbal.holder() == std::nullopt, "failure left device locks held");
    qInfo("PASS: task type %s, %zu beams, sync/session boundaries, lock rejection, cancel and restart",
          task.metaObject()->className(), completed);
}

// 用真实铭辰参数与 Collector 成帧、受控 Handle 代替硬件，检查三种真实协程的启动参数边界。
// 与族层 begin 相同：先经真实 paramsFor 校验量化，再以参数构造铭辰收集器（成帧在型号标签里）。
std::shared_ptr<McztCollector> mcztCollector(const McztDevice &model, const PanTiltModel &target, const std::chrono::milliseconds hold,
                                             const double panSpeed, const double tiltSpeed)
{
    const auto p = std::dynamic_pointer_cast<McztCollector>(model.paramsFor(target, hold, panSpeed, tiltSpeed));
    return p;
}
class SnapshotGimbal final : public GMBDevice<ProbeHandle, McztCollector>
{
    Q_OBJECT
public:
    using GMBDevice::issueGoTo;
    using GMBDevice::issueStop;
    SnapshotGimbal() : GMBDevice("SnapshotGimbal", {}, nullptr) {}
    mutable std::vector<std::vector<unsigned char>> orders;
    mutable QList<std::chrono::milliseconds> holds;
    ~SnapshotGimbal() override { PreDestruction(); }
    bool hasSlipRing() const noexcept override { return true; }
Q_SIGNALS:
    void lockChanged(HandleCore::ResourcePhase) override;
    void mountingChanged(const WorldModel &) override;
    void anglesReady(RxTime at, double pan, double tilt, double azimuth, double elevation) override;
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<SnapshotGimbal, decltype(&SnapshotGimbal::PreDestruction),
                                          HandleBase, DeviceBase>);
        GMBDevice::PreDestruction();
    }
    std::optional<PanTiltModel> decodeStream(std::span<const unsigned char>) override { return std::nullopt; }
    mutable McztDevice builder_{nullptr};
public:
    // 协程发令前对每束预验一次：在此记录真实成帧，检验启动快照逐束一致。
    std::shared_ptr<GMBCollector> paramsFor(const PanTiltModel &target, std::chrono::milliseconds hold,
        const double panSpeed, const double tiltSpeed) const override
    {
        if (const auto result = mcztCollector(builder_, target, hold, panSpeed, tiltSpeed))
        {
            orders.push_back(result->buildStart().front());
            holds.append(hold);
        }
        return builder_.paramsFor(target, hold, panSpeed, tiltSpeed);
    }
};

// 使用铭辰协议的固定字节帧核对手动直发和任务下单的边界。
void manualGimbalCommands()
{
    SnapshotGimbal gimbal;
    const auto state = std::make_shared<ProbeState>();
    const auto takeWrites = [&] { return std::exchange(state->written, {}); };
    require(gimbal.open(ProbeParams{state}) && spinUntil([&] { return gimbal.isOpen(); }), "idle gimbal open failed");
    const auto move = gimbal.paramsFor(PanTiltModel(90, 45), std::chrono::seconds(2), 1, 1);
    require(bool(move), "invalid gimbal test target");
    const auto start = move->buildStart();
    const auto stop = McztCollector::buildStop();
    require(!start.empty() && !stop.empty() && start != stop, "expected distinct gimbal commands");

    require(gimbal.issueGoTo(move) && takeWrites() == start, "manual position did not send the model command");
    gimbal.stop({});
    require(takeWrites().empty(), "manual position left a cancellable run");
    require(!gimbal.issueGoTo({}) && takeWrites().empty(), "null position wrote to transport");
    state->sendSucceeds = false;
    require(!gimbal.issueGoTo(move) && takeWrites() == start, "manual position lost its send failure");
    require(!gimbal.issueStop() && takeWrites() == stop, "manual stop lost its send failure");

    int cancellations = 0;
    state->sendSucceeds = true;
    require(gimbal.begin(move, [&](auto result) {
        require(!result, "close completed an unfinished positioning run");
        ++cancellations;
    }, {}) && takeWrites() == start, "gimbal did not submit the positioning order");
    require(gimbal.issueGoTo(move) && takeWrites() == start && gimbal.issueStop() && takeWrites() == stop
            && cancellations == 0, "manual commands changed the active order");
    gimbal.close();
    require(takeWrites() == stop && cancellations == 1, "close must stop the original order exactly once");
    gimbal.stop({});
    require(takeWrites().empty() && cancellations == 1, "idle withdrawal repeated the stop");
}


bool hasSpeedCodes(const std::vector<unsigned char> &packet, quint16 pan, quint16 tilt)
{
    const auto *bytes = packet.data();
    return packet.size() == McztVocab::DownSize
        && qFromBigEndian<quint16>(bytes + McztVocab::DownPanSpeedOff) == pan
        && qFromBigEndian<quint16>(bytes + McztVocab::DownTiltSpeedOff) == tilt;
}

void mcztParameterSnapshot()
{
    McztDevice gimbal{nullptr};
    require(gimbal.metaObject()->indexOfProperty("panSpeed") == -1
            && gimbal.metaObject()->indexOfProperty("tiltSpeed") == -1, "backend retained editable speeds");
    require(gimbal.paramsFor(0, 0, 2, 40, 2) && gimbal.paramsFor(360, 180, 2, 40, 2)
            && !gimbal.paramsFor(0, -90, 2, 40, 2) && !gimbal.paramsFor(360, 270, 2, 40, 2)
            && !gimbal.paramsFor(0, -90.01, 2, 40, 2) && !gimbal.paramsFor(0, 270.01, 2, 40, 2),
            "preview request does not follow device travel");
    const PanTiltModel target(10, 20);
    const std::chrono::milliseconds hold = std::chrono::seconds(2);
    require(!gimbal.paramsFor(target, hold, NAN, 1.0), "nonfinite speed request accepted");
    const auto original = mcztCollector(gimbal, target, hold, 12.34, 1.26);
    require(original && hasSpeedCodes(original->buildStart().front(), 123, 13), "speed quantization differs");
    const auto changed = mcztCollector(gimbal, target, hold, -100.0, 100.0);
    require(changed && hasSpeedCodes(changed->buildStart().front(), 1, 20), "speed bounds not applied before encoding");
    const auto retry = original->makeSelf();
    require(retry->buildStart() == original->buildStart() && hasSpeedCodes(retry->buildStart().front(), 123, 13),
            "retry rebuilt commands from later settings");

    SnapshotGimbal receiver;
    auto state = std::make_shared<ProbeState>();
    state->waitData = true;
    require(receiver.open(ProbeParams{state}) && spinUntil([&] { return receiver.isOpen(); }), "receiver offline");
    auto local = gimbal.paramsFor(target, hold, 10, 1);
    SimGimbalDevice simulation(nullptr);
    const auto foreign = simulation.paramsFor(target, hold, 10, 1);
    int canceled = 0;
    const std::weak_ptr<const GMBCollector> originalPrototype = local;
    require(local && foreign && receiver.begin(local, [&](auto result) {
        require(!result, "unexpected completed position");
        ++canceled;
    }, {}), "another device of the same model must accept the request");
    local.reset();
    require(originalPrototype.expired(), "active motion retained its prototype after snapshotting");
    require(!receiver.begin(foreign, {}, {}), "another model accepted the motion request");
    receiver.stop({});
    require(canceled == 1, "wrong-model request replaced the active motion");
}

template<class Task>
void taskMotionSnapshot()
{
    auto receive = std::make_shared<ProbeState>(); receive->waitData = true;
    auto cardReceive = std::make_shared<ProbeState>(); cardReceive->waitData = true;
    SnapshotGimbal gimbal;
    RoutingDAQ card(std::make_shared<ConsumeAudit>());
    Task task(nullptr);
    task.addGimbal(&gimbal); task.addCard(&card);
    require(gimbal.open(ProbeParams{receive}) && card.open(ProbeParams{cardReceive})
            && spinUntil([&] { return gimbal.isOpen() && card.isOpen(); }), "snapshot devices offline");
    int hold = 3;
    double panSpeed = 12.3, tiltSpeed = 1.2;
    require(task.start(&gimbal, {&card}, QList<double>(task.beamCount(), 10.0), 20.0, 1, hold, false, {}, panSpeed, tiltSpeed),
            "snapshot task did not start");
    hold = 5;
    panSpeed = 31.0; tiltSpeed = 1.8;
    require(gimbal.orders.size() == static_cast<std::size_t>(task.beamCount())
            && std::ranges::all_of(gimbal.holds, [](auto value) { return value == std::chrono::seconds(3); })
            && std::ranges::all_of(gimbal.orders, [](const auto &p) { return hasSpeedCodes(p, 123, 12); }),
            "task did not forward a single launch snapshot to every collector");
    task.stop();
    gimbal.orders.clear(); gimbal.holds.clear();
    require(task.start(&gimbal, {&card}, QList<double>(task.beamCount(), 10.0), 20.0, 1, hold, false, {}, panSpeed, tiltSpeed)
            && std::ranges::all_of(gimbal.orders, [](const auto &p) { return hasSpeedCodes(p, 310, 18); }),
            "next launch reused the previous snapshot");
    require(std::ranges::all_of(gimbal.holds, [](auto value) { return value == std::chrono::seconds(5); }),
            "next launch reused the previous settling duration");
    task.stop();
}

#include "sim_sampling_checks.h"

void pcapParametersAndSnapshots()
{
    CallbackHandle<PcapHandle> parser([](const QByteArray &, RxTime) {});
    QStringList logs;
    QObject::connect(&parser, &PcapHandle::logMessage, &parser, [&](const std::string &utf8Message) { const QString s = QString::fromUtf8(utf8Message.data(), qsizetype(utf8Message.size())); logs << s; });
    const auto defaults = PcapForm::connectionParameters();
    const auto names = defaults["networkInterfaceOptions"].toStringList();
    const auto parse = [&](int index, QString host, int hp, QString device, int dp, std::optional<QString> mac) {
        return PcapForm::parseParameters(parser, index, host, hp, device, dp, mac, std::chrono::milliseconds(100), 4 << 20);
    };
    require(!parse(-1, "192.168.0.3", 8080, "192.168.0.2", 8080, std::nullopt), "negative NIC index accepted");
    require(!parse(static_cast<int>(names.size()), "192.168.0.3", 8080, "192.168.0.2", 8080, std::nullopt), "past-end NIC index accepted");
    require(logs.size() == 2, "invalid NIC did not log exactly once per submission");
    require(!names.isEmpty(), "parameter probe needs a local enumerated NIC, but never opens it");
    logs.clear();
    require(!parse(0, "256.1.1.1", 8080, "192.168.0.2", 8080, std::nullopt), "invalid host IP accepted");
    require(!parse(0, "192.168.0.3", 8080, "bad", 8080, std::nullopt), "invalid device IP accepted");
    for (const int invalid : {-1, 65536}) {
        require(!parse(0, "192.168.0.3", invalid, "192.168.0.2", 8080, std::nullopt), "host port wrapped");
        require(!parse(0, "192.168.0.3", 8080, "192.168.0.2", invalid, std::nullopt), "device port wrapped");
    }
    require(!parse(0, "192.168.0.3", 8080, "192.168.0.2", 8080, QString("bad")), "invalid MAC accepted");
    require(!parse(0, "192.168.0.3", 8080, "192.168.0.2", 8080, QString()), "required MAC silently switched to ARP");
    require(logs.size() == 8, "parse failures did not each produce one detail log");
    const auto card = parse(0, "192.168.0.3", 0, "192.168.0.2", 65535, QString("00:11:22:33:44:55"));
    const auto network = availableInterfaces().front();
    require(card && card->hostPort == 0 && card->devicePort == 65535
            && card->pcapDeviceName == network.pcapDeviceName && card->hostMAC == network.macAddress
            && card->deviceMAC.toString() == "00:11:22:33:44:55"
            && card->readTimeout == std::chrono::milliseconds(100) && card->kernelBufferBytes == (4 << 20),
            "card connection parameter conversion changed");
    const auto gimbal = PcapForm::parseParameters(parser, 0, "192.168.6.10", 1000, "192.168.6.6", 2000,
                                               std::nullopt, std::chrono::milliseconds(20), 1 << 20);
    require(gimbal && gimbal->deviceMAC == PacketProtocol::EthernetHeader::MAC{}
            && gimbal->readTimeout == std::chrono::milliseconds(20)
            && gimbal->kernelBufferBytes == (1 << 20), "gimbal ARP seed or read policy changed");
    require(logs.size() == 8, "successful conversion emitted an operation log");

    PcapSnapshotHandle handle;
    auto draft = *card;
    const auto original = draft;
    require(handle.open(draft) && spinUntil([&] { return handle.isOpen(); }), "snapshot connection failed");
    draft.hostPort = 12345;
    draft.deviceIPv4 = gimbal->deviceIPv4;
    require(handle.snapshot(0) == original && !handle.open(original), "draft edit or duplicate open changed live connection");
    handle.loseConnection();
    require(spinUntil([&] { return !handle.isOpen(); }), "did not enter reconnect gap");
    require(!handle.open(draft), "reconnect gap accepted a replacement seed");
    require(spinUntil([&] { return handle.opens() == 2 && handle.isOpen(); }), "automatic reconnect failed");
    require(handle.snapshot(1) == original, "automatic reconnect used edited draft");
    require(handle.open(draft) && spinUntil([&] { return handle.opens() == 3 && handle.isOpen(); }), "explicit changed connection failed");
    require(handle.snapshot(2) == draft, "explicit connection ignored current form");
    draft.hostMAC = *PacketProtocol::EthernetHeader::MAC::fromString(
        draft.hostMAC.toString() == "02:00:00:00:00:03" ? "02:00:00:00:00:04" : "02:00:00:00:00:03");
    require(handle.open(draft) && spinUntil([&] { return handle.opens() == 4 && handle.isOpen(); }),
            "host MAC-only change did not replace the connection");
    require(handle.snapshot(3) == draft, "host MAC replacement did not preserve parameters");
    handle.close();
}

int main(int argc, char **argv)
{
#ifdef PROBE_MISSING_ARGUMENTS
    ProbeCore missingArguments;
#endif
#ifdef PROBE_MISSING_DECODE
    MissingDecode missingDecode;
#endif
    QGuiApplication app(argc, argv);
    if (app.arguments().contains("--daq-request-lifecycle"))
    {
        daqTestShutdown();
        collectorParameterContracts();
        acquisitionStartAndSaveSnapshot();
        queuedCompletionDestruction();
        oldCompletionWatchdog(true, false);
        staleAttemptDoesNotConsume();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: DAQ request construction, main-thread consumption, shutdown and cancellation");
        return 0;
    }
    if (app.arguments().contains("--awaiter-handoffs"))
    {
        manualGimbalCommands();
        awaiterHandoffs();
        requestResubmission();
        coroutineContracts();
        rejectedRequestCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        return 0;
    }
    if (app.arguments().contains("--request-resubmission"))
    {
        requestResubmission();
        coroutineContracts();
        rejectedRequestCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: existing cancellation, rejection and completed-frame consumption unchanged");
        return 0;
    }
    if (app.arguments().contains("--coro-contracts"))
    {
        coroutineContracts();
        rejectedRequestCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: rejection cleanup and completed-frame retention unchanged");
        return 0;
    }
    if (app.arguments().contains("--rejected-requests"))
    {
        rejectedRequestCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: completed frames retained after group failure and cancellation");
        return 0;
    }
    if (app.arguments().contains("--reject-foreign-close") || app.arguments().contains("--reject-self-close"))
    {
        qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &, const QString &message) {
            if (type == QtFatalMsg)
            {
                std::fprintf(stderr, "%s\n", message.toUtf8().constData());
                std::fflush(stderr);
                std::_Exit(86);
            }
        });
        ProbeHandle *source = nullptr;
        CallbackHandle<ProbeHandle> handle([&](const QByteArray &, RxTime) { source->close(); });
        source = &handle;
        if (app.arguments().contains("--reject-foreign-close"))
        {
            std::jthread other([&] { handle.close(); });
            other.join();
        }
        else
        {
            require(handle.open({std::make_shared<ProbeState>()}), "self-close probe start failed");
            require(handle.wait(5000), "self-close probe timed out");
        }
        qFatal("invalid close unexpectedly returned");
    }
    if (app.arguments().contains("--log-only")) { qmlThreadLogging(); return 0; }
    mcztParameterSnapshot();
    taskMotionSnapshot<FixedTask>();
    taskMotionSnapshot<CycleTask>();
    taskMotionSnapshot<SnakeTask>();
    qInfo("PASS: Mczt typed speed snapshots, three task launches, next-start changes and retry packet preservation");
    if (app.arguments().contains("--task-sequences"))
    {
        taskSequence<FixedTask>( {0, 0, 0, 0}, {false, false, false, false});
        taskSequence<CycleTask>( {0, 1, 2, 3, 0, 1, 2, 3, 0},
                     {false, false, false, true, false, false, false, true, false});
        taskSequence<SnakeTask>( {0, 1, 2, 3, 2, 1, 0, 1, 2, 3, 2, 1, 0, 1},
                     {false, false, false, true, false, false, true, false, false, true, false, false, true, false});
        return 0;
    }
    if (app.arguments().contains("--start-replacement"))
    {
        onlineReplacement();
        acquisitionStartAndSaveSnapshot();
        for (const bool timedNext : {false, true})
            for (const bool stopBeforeNext : {false, true})
                oldCompletionWatchdog(timedNext, stopBeforeNext);
        queuedCompletionsWatchdog();
        staleAttemptDoesNotConsume();
        staleAttemptDoesNotConsume(true);
        qInfo("PASS: online replacement, admission order, new watchdog policy and old completion ownership");
        return 0;
    }
    handleShutdown();
    handleCloseConstraints();
    for (int i = 0; i < 12; ++i)
    {
        callbackShutdown(false);
        callbackShutdown(true);
        connectingShutdown();
        reconnectShutdown();
        pcapParametersAndSnapshots();
    }
    angleHistorySampling();
    synthesisHistory();
    mainThreadSampling();
    samplingShutdownAndStaleFrame();
    qmlThreadLogging();
    queuedArrivalTime();
    repeatedConnect();
    daqTestShutdown();
    liveDevices();
    borrowedDeviceDestruction();
    queuedCompletionDestruction();
    acquisitionStartAndSaveSnapshot();
    collectorParameterContracts();
    rejectedRequestCleanup();
    teardownSendFailures();
    for (const bool oldHasRun : {false, true})
        for (const bool replaceConnection : {false, true})
            synchronousConnectionCleanup(oldHasRun, replaceConnection);
    for (const bool timedNext : {false, true})
        reconnectBeforeQueuedConnection(timedNext);
    manualSendFailures();
    lockHolderOwnership();
    mountingLockChecks();
    taskPreflight();
    taskPageIsolation();
    for (const bool acquiring : {false, true})
    {
        taskDestruction<FixedTask>(acquiring);
        taskDestruction<CycleTask>(acquiring);
        taskDestruction<SnakeTask>(acquiring);
    }
    acquisitionTaskContext();
    for (const bool timedNext : {false, true})
        for (const bool stopBeforeNext : {false, true})
            oldCompletionWatchdog(timedNext, stopBeforeNext);
    queuedCompletionsWatchdog();
    staleAttemptDoesNotConsume();
    for (int mode = 0; mode < 5; ++mode) partialGroupCompletion(mode);
    qInfo("PASS: concepts, pure hooks, concrete/base destruction, receive callback waits, cancellation, connecting/reconnect shutdown, QML log thread/queued poses, live devices, typed begin, onConsume, old completion watchdog, synchronous close/reopen, queued connection phases preserve new task, partial failure/cancel/close retention");
}

#include "probe.moc"
