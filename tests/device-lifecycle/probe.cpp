#include "CallbackHandle.h"
#include "ChartTypes.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <mutex>
#include <vector>
#include <QEvent>
#include <QCoreApplication>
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
    std::vector<std::reference_wrapper<GMBDeviceBase>> gimbals() { return {sqaf, mczt, simGimbal}; }
    std::vector<std::reference_wrapper<DAQDeviceBase>> cards() { return {hfnl, q450, q640, sim}; }
};

// 用确定性屏障卡住回调，避免靠睡眠碰运气重现退出竞态。
void require(bool ok, const char *message)
{
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); qFatal("%s", message); }
}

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
    void connectionChanged(HandleCore::ResourcePhase) override;
    void logMessage(const QString &text) const final;
private:
    std::shared_ptr<ProbeConn> connOpen(const ProbeParams &params) override
    {
        opening_.store(params.state);
        params.state->opening.release();
        if (params.state->delayOpen) acquire(params.state->allowOpen);
        return std::make_shared<ProbeConn>(params.state);
    }
    bool connLoop(std::shared_ptr<ProbeConn> conn,
        std::function<void(std::shared_ptr<ProbeConn>, const QByteArray &, RxTime)> sink) override
    {
        const auto state = conn->state;
        state->loopEntered.release(); // 实际 Handle 已发布连接并发出 true；不要求 GUI 泵事件。
        do
        {
            if (state->waitData) acquire(state->allowData);
            if (state->repeatData && state->breaking.available() != 0) break;
            sink(conn, state->payload, state->at);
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
    bool connSend(std::shared_ptr<ProbeConn> conn, const QByteArray &bytes) const override
    {
        if (!conn)
        {
            Q_EMIT logMessage(QStringLiteral("设备未连接，无法发送数据"));
            return false;
        }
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
            Q_EMIT logMessage(QStringLiteral("测试传输发送失败"));
            return false;
        }
        return true;
    }
    RXRuling onRX(const QByteArray &raw, RxTime at, std::shared_ptr<ProbeConn>) override
    {
        return {raw, RXRuling::Decode, at};
    }
    TXRuling onTX(const QByteArray &raw, std::shared_ptr<ProbeConn>) const override
    {
        return {raw, TXRuling::Encode};
    }
    std::atomic<std::shared_ptr<ProbeState>> opening_;
};

// 实际 Handle 重连机制配受控传输：不打开 Npcap、不访问硬件。
class PcapSnapshotHandle final : public Handle<PcapParams, PcapParams>
{
    Q_OBJECT
public:
    PcapSnapshotHandle() = default;
    ~PcapSnapshotHandle() override { close(); }
    void loseConnection() { clean_.store(false); loop_.release(); }
    int opens() const { const std::lock_guard guard(gate_); return static_cast<int>(opened_.size()); }
    PcapParams snapshot(int i) const { const std::lock_guard guard(gate_); return opened_.at(i); }
Q_SIGNALS:
    void connectionChanged(HandleCore::ResourcePhase) override;
    void logMessage(const QString &) const final;
private:
    void onData(const QByteArray &, RxTime) override {}
    std::shared_ptr<PcapParams> connOpen(const PcapParams &params) override
    {
        const std::lock_guard guard(gate_);
        opened_.push_back(params);
        return std::make_shared<PcapParams>(params);
    }
    bool connLoop(std::shared_ptr<PcapParams>,
        std::function<void(std::shared_ptr<PcapParams>, const QByteArray &, RxTime)>) override
    {
        loop_.acquire();
        return clean_.exchange(true);
    }
    void connBreak(std::shared_ptr<PcapParams>) const override { clean_.store(true); loop_.release(); }
    bool connSend(std::shared_ptr<PcapParams>, const QByteArray &) const override { return true; }
    RXRuling onRX(const QByteArray &, RxTime, std::shared_ptr<PcapParams>) override { return {}; }
    TXRuling onTX(const QByteArray &, std::shared_ptr<PcapParams>) const override { return {}; }
    mutable QSemaphore loop_;
    mutable std::atomic<bool> clean_{true};
    mutable std::mutex gate_;
    std::vector<PcapParams> opened_;
};

class ProbeCollector final : public Collector<QByteArray>
{
public:
    explicit ProbeCollector(QList<QByteArray> stopCommands = {}) : stopCommands_(std::move(stopCommands)) {}
    std::shared_ptr<ProbeCollector> makeSelf() const { return std::make_shared<ProbeCollector>(stopCommands_); }
    bool settled() const override { return false; }
    QList<QByteArray> buildStart() const override { return {}; }
    QList<QByteArray> buildStop() const override { return stopCommands_; }
    int timeoutMs() const override { return 0; }
private:
    void onFeed(const std::optional<QByteArray> &, RxTime) override {}
    const QList<QByteArray> stopCommands_;
};

// 流处理必须在创建机制对象时显式提供；不再依赖业务虚函数。
class ProbeCore final : public Device<ProbeHandle, ProbeCollector>
{
    Q_OBJECT
public:
    using Device::Device;
    ~ProbeCore() override { PreDestruction(); }
Q_SIGNALS:
    void lockChanged(HandleCore::ResourcePhase) override;
private:
    void PreDestruction() noexcept final { Device::PreDestruction(); }
};
static_assert(std::derived_from<ProbeCore, ProbeHandle>);
static_assert(!std::derived_from<DeviceBase, QObject>);
static_assert(!std::is_default_constructible_v<ProbeCore> && std::is_final_v<ProbeCore>);

class ProbeDevice final : public QObject
{
public:
    explicit ProbeDevice(std::shared_ptr<ProbeState> state)
        : state_(std::move(state)), sentinel_{state_},
          core_(new ProbeCore({}, {}, [this](const QByteArray &raw, RxTime) -> std::optional<QByteArray> {
              ++state_->active; ++state_->callbacks;
              Q_EMIT core_->logMessage(QStringLiteral("probe stream message"));
              state_->entered.release();
              acquire(state_->allowCallback);
              require(state_->cleanups == 0 && state_->membersDestroyed == 0, "callback saw destroyed state");
              --state_->active;
              return raw;
          }, {}, this)) {}
    ~ProbeDevice() override { PreDestruction(); }
    ProbeCore &device() { return *core_; }
private:
    void PreDestruction() noexcept
    {
        static_assert(FinalDevice<ProbeDevice, decltype(&ProbeDevice::PreDestruction)>);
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

class SimCardTestCore final : public Device<ProbeHandle, SimCardCollector>
{
    Q_OBJECT
public:
    using Device::Device;
    ~SimCardTestCore() override { PreDestruction(); }
Q_SIGNALS:
    void lockChanged(HandleCore::ResourcePhase) override;
private:
    void PreDestruction() noexcept final { Device::PreDestruction(); }
};
// 云台族直接继承 Device：缺解析口或缺 Qt 信号覆写都仍是抽象类。
class MissingDecode : public GMBDevice<ProbeHandle, SimGimbalCollector>
{
public:
    MissingDecode() : GMBDevice({}, {}, nullptr) {}
    bool withinTravel(double, double) const override { return true; }
    bool hasSlipRing() const noexcept override { return true; }
private:
public:
    std::optional<GMBMoveParameters> paramsFor(const PanTiltModel &target, std::chrono::milliseconds hold,
        const std::optional<GMBMoveParameters::Speeds> &speeds) const override { return GMBMoveParameters{target, hold, speeds}; }
private:
    std::shared_ptr<SimGimbalCollector> makeMoveCollector(const GMBMoveParameters &) const override { return {}; }
    bool issueGoTo(const std::optional<GMBMoveParameters> &) override { return false; }
    bool issueStop() override { return false; }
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
        static_assert(FinalDevice<WithDecode, decltype(&WithDecode::PreDestruction)>);
        MissingDecode::PreDestruction();
    }
    std::optional<PanTiltModel> decodeStream(const QByteArray &) override { return PanTiltModel(10, 20); }

};

class NonFinal : public QObject
{
public:
    virtual void PreDestruction() noexcept {}
};
static_assert(DeviceLifecycleLayer<NonFinal, decltype(&NonFinal::PreDestruction)>
              && !FinalDevice<NonFinal, decltype(&NonFinal::PreDestruction)>);
static_assert(!DeviceLifecycleLayer<NonFinal, void (NonFinal::*)(int) noexcept>);
static_assert(!DeviceLifecycleLayer<NonFinal, void (NonFinal::*)()>);

// 对末端、模板父层和公共基类都不能从外部启动预析构。
template <typename T>
concept PublicPreDestruction = requires(T &device) { device.PreDestruction(); };
static_assert(!PublicPreDestruction<DeviceBase>);
static_assert(!PublicPreDestruction<Device<ProbeHandle, ProbeCollector>>);
static_assert(!PublicPreDestruction<DAQDevice<SimCardTestCore>>);
static_assert(!PublicPreDestruction<GMBDevice<ProbeHandle, SimGimbalCollector>>);
static_assert(!PublicPreDestruction<LidarQDevice<LidarQGeometry::Geo450x200, LidarQ450x200Core>>);
static_assert(!PublicPreDestruction<ProbeDevice> && !PublicPreDestruction<WithDecode>);
static_assert(!PublicPreDestruction<SqafDevice> && !PublicPreDestruction<McztDevice> && !PublicPreDestruction<SimGimbalDevice>);
static_assert(!PublicPreDestruction<HfnlDevice> && !PublicPreDestruction<SimCardDevice>);
static_assert(!PublicPreDestruction<LidarQ450x200Device> && !PublicPreDestruction<LidarQ640x128Device>);

struct WorkerState
{
    QSemaphore entered, finish, shutdownEntered;
    std::atomic<int> active = 0, cleanups = 0, processed = 0, threadStops = 0, destroyed = 0;
    QThread *const ownerThread = QThread::currentThread();
    QPointer<QThread> processingThread; // 仅主线程登记及析构时观察，不延长线程对象寿命。
};

class BlockingDAQ final : public DAQDevice<SimCardTestCore>
{
public:
    explicit BlockingDAQ(std::shared_ptr<WorkerState> state, const bool failConstruction = false)
        : DAQDevice({}, {}, nullptr), state_(std::move(state))
    {
        state_->processingThread = this;
        QObject::connect(this, &QThread::finished, this, [state = state_] { ++state->threadStops; }, Qt::DirectConnection);
        startProcessing();
        if (failConstruction) throw std::runtime_error("injected final constructor failure");
    }
    ~BlockingDAQ() override { PreDestruction(); }
private:
    void run() override
    {
        struct Lifetime
        {
            std::shared_ptr<WorkerState> state;
            ~Lifetime()
            {
                require(QThread::currentThread() == state->processingThread.data()
                        && state->active == 0, "processor must be destroyed on its own thread after processing");
                ++state->destroyed;
            }
        } lifetime{state_};
        consumeFrames([state = state_](const std::shared_ptr<const SimCardCollector> &) {
            require(QThread::currentThread() == state->processingThread.data()
                    && QThread::currentThread() != state->ownerThread, "DAQ consumption thread mismatch");
            ++state->active;
            state->entered.release();
            acquire(state->finish);
            require(state->cleanups == 0, "DAQ state cleaned before worker finished");
            ++state->processed;
            --state->active;
        });
    }
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<BlockingDAQ, decltype(&BlockingDAQ::PreDestruction)>);
        state_->shutdownEntered.release();
        DAQDevice::PreDestruction();
        require(state_->active == 0, "DAQ cleanup overlapped worker");
        ++state_->cleanups;
    }
    const std::shared_ptr<WorkerState> state_;
};

void workerOwnership()
{
    auto state = std::make_shared<WorkerState>();
    auto device = std::make_unique<BlockingDAQ>(state);
    require(state->processingThread == device.get() && state->destroyed == 0,
            "family is not its own processing thread");
    device.reset();
    require(state->processingThread.isNull() && state->destroyed == 1
            && state->threadStops == 1 && state->cleanups == 1,
            "local processor did not end with its run scope");
}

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
void handleStopConstraints()
{
    const auto reject = [](const QString &mode, const QByteArray &message) {
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {mode});
        require(child.waitForFinished(5000), "Handle stop constraint probe timed out");
        require(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 86
                    && child.readAllStandardError().trimmed() == message,
                "Handle did not reject invalid stop at its own boundary");
    };
    reject("--reject-foreign-stop", "Handle close must run on its owning thread");
    reject("--reject-self-stop", "Handle cannot wait for its own receive callback");
}

void callbackShutdown(bool throughBase)
{
    auto state = std::make_shared<ProbeState>();
    auto device = std::make_unique<ProbeDevice>(state);
    require(device->device().open(ProbeParams{state}), "open failed");
    acquire(state->entered);
    int canceled = 0, unlocked = 0, retired = 0;
    QObject::connect(&device->device(), &QObject::destroyed, device.get(), [&] {
        require(state->active == 0 && state->cleanups == 0 && state->membersDestroyed == 0,
                "QObject destruction must follow callback exit and precede derived cleanup");
        ++retired;
    });
    auto lock = std::make_shared<DeviceLock>(QStringLiteral("probe"));
    lock->arm([&] { ++unlocked; });
    require(device->device().tryLock(lock), "lock failed");
    require(device->device().start(std::make_shared<ProbeCollector>(), [&](auto result) {
        require(!result && state->active == 1 && state->cleanups == 0 && state->membersDestroyed == 0,
                "close must cancel before break without destroying callback dependencies");
        ++canceled;
    }, lock), "run start failed");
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
    require(canceled == 1 && unlocked == 1 && retired == 1 && state->cleanups == 1 && state->membersDestroyed == 1,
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
    Q_EMIT task.logMessage(QStringLiteral("启动检查"));
    task.stop();
    require(audit.messages == QStringList{QStringLiteral("启动检查"), QStringLiteral("没有在跑的任务")},
            "task settings or operation log missing or duplicated");
    TaskBase *source = &task;
    require(source != nullptr, "task log source is not TaskBase");
    std::jthread worker([&] { Q_EMIT source->logMessage(QStringLiteral("task worker message")); });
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
        gimbal->open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
        require(spinUntil([&] { return angles > before; }), "reopened gimbal produced no data");
        gimbal->close();
        require(!gimbal->device().isOpen(), "ordinary close failed");
        QCoreApplication::processEvents();
    }
    gimbal->open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(spinUntil([&] { return gimbal->device().isOpen(); }), "final reopen failed");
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
    require(gimbal.device().open(ProbeParams{source}), "timestamp probe did not open");
    acquire(source->afterData); // Handle → Device → GMB 投递完成，主线程尚未处理队列。
    source->at += std::chrono::hours(24);
    require(gimbal.published == 0, "pose published before the GUI event queue ran");
    require(spinUntil([&] { return gimbal.published == 1; }), "queued pose was not published");
    require(gimbal.receivedAt == expected, "queued arrival time changed or lost precision");
    require(gimbal.receiverThread == QThread::currentThread(), "pose was not published on the GUI thread");
}

void workerShutdown()
{
    auto receive = std::make_shared<ProbeState>();
    auto worker = std::make_shared<WorkerState>();
    receive->waitData = true;
    receive->payload = QByteArray(SimCardConfig::frameBytes, '\0');
    auto device = std::make_unique<BlockingDAQ>(worker);
    int retired = 0;
    bool testCanceledBeforeParent = false;
    QObject::connect(&device->device(), &SimCardTestCore::lockChanged, device.get(), [&, source = device.get()] {
        if (!source->device().holder().has_value() && !testCanceledBeforeParent && retired == 0 && worker->threadStops == 1)
        {
            require(source->device().isOpen() && receive->stops == 1,
                    "test cancellation must use the live parent before parent cleanup");
            testCanceledBeforeParent = true;
        }
    });
    QObject::connect(&device->device(), &QObject::destroyed, device.get(), [&] {
        require(worker->active == 0 && worker->threadStops == 1 && worker->cleanups == 0
                && testCanceledBeforeParent && receive->breaking.available() > 0,
                "DAQ destruction preceded thread exit or followed derived cleanup");
        ++retired;
    });
    require(device->device().open(ProbeParams{receive}), "DAQ open failed");
    require(spinUntil([&] { return device->device().isOpen(); }), "DAQ connection failed");
    device->startTest(1, false, {}, QStringLiteral("ProbeTest"));
    require(device->device().holder().has_value(), "DAQ test start failed");
    receive->allowData.release();
    require(spinUntil([&] { return worker->active == 1; }), "automatic onConsume missing");
    std::jthread release([&] {
        acquire(worker->shutdownEntered);
        require(worker->active == 1 && worker->cleanups == 0, "worker wait skipped");
        worker->finish.release();
    });
    device.reset();
    release.join();
    require(worker->active == 0 && worker->cleanups == 1 && worker->processed == 1 && retired == 1
            && worker->threadStops == 1 && worker->destroyed == 1 && receive->stops == 1,
            "worker shutdown failed");
}

void workerConstructionFailure()
{
    auto state = std::make_shared<WorkerState>();
    bool failed = false;
    try {
        BlockingDAQ device(state, true);
    } catch (const std::runtime_error &) {
        failed = true;
    }
    require(failed && state->threadStops == 1 && state->destroyed == 1 && state->cleanups == 0,
            "final constructor failure did not stop worker without final pre-destruction");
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
    property QtObject gimbal: QtObject {
        function worldHistory(begin, end) { return card.chart ? card.chart.worldHistory(begin, end) : undefined }
    }
    function worldHistory(source, begin, end) { return source.worldHistory(begin, end) }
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
        QObject::connect(&card, &SimCardDevice::specReady, &card, [&](const QVector<double> &values) {
            require(values.size() == SimCardConfig::geometry.row * SimCardConfig::geometry.col, "invalid live spectrum");
            ++frames;
        });
        AngleChartItem history(gimbal.chartParameters().value("configuration").toMap());
        module->setProperty("chart", QVariant::fromValue(&history));
        gimbal.setParent(module->property("gimbal").value<QObject *>());
        card.setParent(module.get());
        QObject::connect(&gimbal, &SimGimbalDevice::anglesReady, &history, &AngleChartItem::append);
        gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
        require(spinUntil([&] {
            const auto now = std::chrono::system_clock::now();
            return !history.worldHistory(now, now).empty();
        }), "no virtual gimbal data");
        card.open();
        require(spinUntil([&] { return card.device().isOpen(); }), "virtual card did not connect");
        card.startTest(1, false, {});
        require(card.device().holder().has_value(), "test acquisition did not start");
        require(spinUntil([&] { return frames > 0; }), "no processed spectrum from live DAQ");
        // 自然逆序析构先停虚拟卡，再销毁它借用的云台。
    }
    QCoreApplication::processEvents();
}


// 完成/取消次序由屏障控制，整个断言经过真实 Device、begin、Qt 信号和 worker。
struct FeedGate { QSemaphore entered, proceed; };
class RoutingCollector final : public DAQCollector
{
public:
    static std::shared_ptr<const RoutingCollector> createPrototype(int accumSec, DAQContext context)
    { return std::make_shared<const RoutingCollector>(NoWatchdogMs, std::move(context), nullptr, accumSec); }
    RoutingCollector(int timeout, DAQContext context = {}, std::shared_ptr<FeedGate> gate = {}, int accumSec = 0,
                     std::shared_ptr<std::atomic_int> mainSettledChecks = {})
        : DAQCollector(std::move(context)), accumulation(accumSec), timeout_(timeout), gate_(std::move(gate)),
          mainSettledChecks_(std::move(mainSettledChecks)) {}
    const int accumulation;
    std::shared_ptr<RoutingCollector> makeSelf() const
    { return std::make_shared<RoutingCollector>(timeout_, context(), gate_, accumulation, mainSettledChecks_); }
    bool settled() const override
    {
        // 只在本专项启用：收包/worker 的判齐照常，单独观察主线程是否重复裁定完成结果。
        if (mainSettledChecks_ && QThread::currentThread() == QCoreApplication::instance()->thread())
            ++*mainSettledChecks_;
        return !buf_.isEmpty();
    }
    const QByteArray &constFrame() const { return buf_; }
    QList<QByteArray> buildStart() const override { return {QByteArray("start")}; }
    QList<QByteArray> buildStop() const override { return {QByteArray("stop")}; }
    int timeoutMs() const override { return timeout_; }
private:
    void onFeed(const std::optional<QByteArray> &item, RxTime at) override
    {
        if (gate_) { gate_->entered.release(); acquire(gate_->proceed); }
        buf_ = *item;
        frameTime_ = at;
    }
    const int timeout_;
    const std::shared_ptr<FeedGate> gate_;
    const std::shared_ptr<std::atomic_int> mainSettledChecks_;
    QByteArray buf_;
};
Q_DECLARE_METATYPE(std::shared_ptr<const RoutingCollector>)

class WrongFactory : public DAQCollector
{
public:
    std::shared_ptr<DAQCollector> makeSelf() const;
};
// 接入约束检查实际声明来源：正常继承及 using 均可，同名隐藏和追加重载不可。
struct InheritedFeed : DAQCollector
{
    std::shared_ptr<InheritedFeed> makeSelf() const;
};
struct UsingFeed : InheritedFeed
{
    using InheritedFeed::feed;
    std::shared_ptr<UsingFeed> makeSelf() const;
};
struct HiddenFeed : InheritedFeed
{
    bool feed(const QByteArray &, RxTime);
    std::shared_ptr<HiddenFeed> makeSelf() const;
};
struct OverloadedFeed : InheritedFeed
{
    using InheritedFeed::feed;
    bool feed(QByteArray &&, RxTime);
    std::shared_ptr<OverloadedFeed> makeSelf() const;
};
static_assert(CollectorLike<InheritedFeed> && CollectorLike<UsingFeed>);
static_assert(!CollectorLike<HiddenFeed> && !CollectorLike<OverloadedFeed>);
static_assert(!CollectorLike<int>);
static_assert(!DAQCollectorLike<WrongFactory>);
// 静态原型入口必须可按本族参数调用，并精确交出只读自身；makeSelf 仍单独检查。
struct MissingPrototype : DAQCollector
{
    std::shared_ptr<MissingPrototype> makeSelf() const;
};
struct MemberPrototype : DAQCollector
{
    std::shared_ptr<MemberPrototype> makeSelf() const;
    std::shared_ptr<const MemberPrototype> createPrototype(int, DAQContext);
};
struct MutablePrototype : DAQCollector
{
    std::shared_ptr<MutablePrototype> makeSelf() const;
    static std::shared_ptr<MutablePrototype> createPrototype(int, DAQContext);
};
struct ForeignPrototype : DAQCollector
{
    std::shared_ptr<ForeignPrototype> makeSelf() const;
    static std::shared_ptr<const DAQCollector> createPrototype(int, DAQContext);
};
struct WrongPrototypeArguments : DAQCollector
{
    std::shared_ptr<WrongPrototypeArguments> makeSelf() const;
    static std::shared_ptr<const WrongPrototypeArguments> createPrototype();
};
static_assert(!DAQCollectorLike<MissingPrototype> && !DAQCollectorLike<MemberPrototype>);
static_assert(!DAQCollectorLike<MutablePrototype> && !DAQCollectorLike<ForeignPrototype>);
static_assert(!DAQCollectorLike<WrongPrototypeArguments>);
static_assert(DAQCollectorLike<RoutingCollector>);
static_assert(DAQCollectorLike<HfnlCollector> && DAQCollectorLike<SimCardCollector>);
static_assert(DAQCollectorLike<LidarQ450x200Collector> && DAQCollectorLike<LidarQ640x128Collector>);
static_assert(!std::same_as<LidarQ450x200Collector, LidarQ640x128Collector>);
static_assert(GMBCollectorLike<SqafCollector> && GMBCollectorLike<McztCollector> && GMBCollectorLike<SimGimbalCollector>);
static_assert(!std::same_as<SqafCollector, McztCollector> && !std::same_as<SqafCollector, SimGimbalCollector>);

struct ConsumeAudit
{
    std::mutex mutex;
    std::vector<std::shared_ptr<const RoutingCollector>> frames;
    std::vector<std::shared_ptr<const RoutingCollector>> snapshot()
    {
        const std::lock_guard guard(mutex);
        return frames;
    }
};
// 机制专项的观测型号：显式安装消费回调，验证 GUI 提交先于完成通知。
// 生产 consumeFrames 的线程及局部资源寿命由 BlockingDAQ 和实机型采样专项覆盖。
class RoutingTestCore final : public Device<ProbeHandle, RoutingCollector>
{
    Q_OBJECT
public:
    using Device::Device;
    ~RoutingTestCore() override { PreDestruction(); }
Q_SIGNALS:
    void lockChanged(HandleCore::ResourcePhase) override;
private:
    void PreDestruction() noexcept final { Device::PreDestruction(); }
};
class RoutingDAQ final : public DAQDevice<RoutingTestCore>
{
    Q_OBJECT
public:
    explicit RoutingDAQ(std::shared_ptr<ConsumeAudit> audit)
        : DAQDevice({}, {}, nullptr), audit_(std::move(audit))
    {
        QThread::start();
        initialized_.acquire();
    }
    ~RoutingDAQ() override { PreDestruction(); }
Q_SIGNALS:
    void submitted(const std::shared_ptr<const RoutingCollector> &frame);
private:
    void run() override
    {
        QObject anchor;
        auto processor = [audit = audit_](const std::shared_ptr<const RoutingCollector> &frame) {
            require(QThread::currentThread() != QCoreApplication::instance()->thread(), "consume ran on GUI");
            require(frame && frame->settled(), "consume received unfinished collector");
            const std::lock_guard guard(audit->mutex);
            audit->frames.push_back(frame);
        };
        device().setOnConsume([this, &anchor, &processor](std::shared_ptr<const RoutingCollector> frame) {
            QMetaObject::invokeMethod(&anchor, [&processor, frame] { processor(frame); }, Qt::QueuedConnection);
            Q_EMIT submitted(frame);
        });
        initialized_.release();
        exec();
    }
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<RoutingDAQ, decltype(&RoutingDAQ::PreDestruction)>);
        DAQDevice::PreDestruction();
    }
    const std::shared_ptr<ConsumeAudit> audit_;
    QSemaphore initialized_;
};

void queuedCompletionDestruction()
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    auto device = std::make_unique<RoutingDAQ>(audit);
    require(device->device().open(ProbeParams{state}) && spinUntil([&] { return device->device().isOpen(); }), "queued completion open failed");
    require(device->begin(device->collectorFor(1, {}), [](auto) { qFatal("completion delivered after device destruction"); }, {}),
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
    QObject::connect(&card.device(), &RoutingTestCore::lockChanged, &card, [&] { ++statusChanges; });
    card.cancelTest();
    card.cancelTest();
    require(statusChanges == 0 && !card.device().holder().has_value(), "idle cancel changed device state");
    require(card.device().open(ProbeParams{state}) && spinUntil([&] { return card.device().isOpen(); }), "save probe open failed");
    state->sendSucceeds = false;
    bool called = false;
    require(card.begin(card.collectorFor(1, {}), [&](auto frame) { require(!frame, "canceled failed send produced data"); called = true; }, {}) && !called,
            "failed command without watchdog rejected an admitted request");
    card.device().stop({});
    require(called, "failed send request was not retained for cancellation");
    state->sendSucceeds = true;
    card.startTest(1, true, QUrl(QStringLiteral("https://example.invalid/")), "ProbeTest");
    require(!card.device().holder().has_value() && state->starts == 1, "non-local save URL started acquisition");
    card.startTest(1, true, {}, "ProbeTest");
    require(!card.device().holder().has_value() && state->starts == 1, "empty save URL started acquisition");
    int accumSec = 3;
    QString sessionDir = QStringLiteral("ProbeTest");
    auto folder = QUrl::fromLocalFile(QDir::tempPath() + QStringLiteral("/测试 空格#100%"));
    for (const bool save : {true, false})
    {
        const auto expectedDirectory = folder;
        const int expectedAccumulation = accumSec;
        const auto expectedSession = sessionDir;
        card.startTest(accumSec, save, folder, sessionDir);
        sessionDir = QStringLiteral("NextTest");
        require(card.device().holder().has_value(), "test start did not own lock");
        // 调用者继续编辑；协程不得回读调用者，也不得引用参数的临时对象。
        folder = QUrl::fromLocalFile(QDir::tempPath() + QStringLiteral("/下次采集"));
        ++accumSec;
        for (int i = 0; i < 2; ++i)
        {
            const auto count = audit->snapshot().size();
            state->allowData.release();
            acquire(state->afterData);
            require(spinUntil([&] { return audit->snapshot().size() == count + 1; }), "test frame not consumed");
            const auto frame = audit->snapshot().back();
            require(frame->accumulation == expectedAccumulation && frame->context().sessionDir == expectedSession
                    && frame->context().saveRoot.has_value() == save
                    && (!save || QUrl::fromLocalFile(frame->context().saveRoot->absolutePath()) == expectedDirectory),
                    "test loop did not retain clicked accumulation and save snapshot");
        }
        card.cancelTest();
        require(!card.device().holder().has_value(), "test stop retained lock");
        const int afterCancel = statusChanges;
        card.cancelTest();
        require(statusChanges == afterCancel, "repeated cancel released the lock twice");
    }
    state->sendSucceeds = false;
    card.startTest(1, false, {}, "ProbeTest");
    require(card.device().holder().has_value(), "failed send prematurely ended test");
    card.cancelTest();
    require(!card.device().holder().has_value(), "canceling failed send retained lock");
    const int afterFailure = statusChanges;
    card.cancelTest();
    require(statusChanges == afterFailure, "canceling a finished coroutine changed device state");
}

// 借用者仍存活时先删除设备，不能依赖固定 DeviceHub 的逆序成员析构。
void retiringBorrowedDevice()
{
    for (const bool removeGimbal : {true, false})
    {
        QQmlEngine engine;
        auto module = samplingModule(engine);
        auto gimbal = std::make_unique<SimGimbalDevice>(module->property("gimbal").value<QObject *>());
        auto card = std::make_unique<SimCardDevice>(SimCardDevice::Mounts{*gimbal}, module.get());
        FixedTask task(nullptr);
        auto *mountIdentity = gimbal.get();
        auto *cardIdentity = card.get();
        task.addGimbal(gimbal.get());
        task.addCard(card.get());
        QSignalSpy removed(&task, &TaskBase::deviceRemoved);
        AngleChartItem history(gimbal->chartParameters().value("configuration").toMap());
        module->setProperty("chart", QVariant::fromValue(&history));
        QObject::connect(gimbal.get(), &SimGimbalDevice::anglesReady, &history, &AngleChartItem::append);
        gimbal->open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
        card->open();
        require(spinUntil([&] {
            const auto now = std::chrono::system_clock::now();
            return card->device().isOpen() && !history.worldHistory(now, now).empty();
        }), "retirement fixtures did not connect");
        require(task.start(mountIdentity, {cardIdentity}, {17.0}, 60.0, 1, 2, false, {}, {}) && task.running(), "retirement task did not start");
        if (removeGimbal)
        {
            gimbal.reset();
            require(!task.running() && removed.count() == 1 && removed[0][0].value<QObject *>() == mountIdentity
                    && !task.start(mountIdentity, {cardIdentity}, {17.0}, 60.0, 1, 2, false, {}, {}), "task retained retired gimbal");
            require(!card->device().isOpen() && card->mountOptions().isEmpty(), "simulator retained retired mount");
        }
        else
        {
            card.reset();
            require(!task.running() && removed.count() == 1 && removed[0][0].value<QObject *>() == cardIdentity
                    && !task.start(mountIdentity, {cardIdentity}, {17.0}, 60.0, 1, 2, false, {}, {}), "task retained retired card");
            require(!gimbal->device().holder().has_value(), "surviving gimbal remained locked");
        }
        QCoreApplication::processEvents();
    }
}

void sourceTypeChecks()
{
    int mismatches = 0;
    DeviceFixture hub;
    const auto cards = hub.cards();
    const auto checkFactory = []<typename C>(DAQDeviceBase &device) {
        const DAQContext context{WorldModel(10, 20), QDir("."), QStringLiteral("factory-context"), true};
        const auto proto = std::dynamic_pointer_cast<const C>(device.collectorFor(3, context));
        require(proto && !proto->settled(), "family factory did not return a fresh correctly typed prototype");
        const auto &received = proto->context();
        require(received.pose && received.pose->azimuth() == 10 && received.pose->elevation() == 20
                && received.saveRoot == context.saveRoot && received.sessionDir == context.sessionDir && received.sync,
                "family factory lost acquisition context");
        const auto runtime = proto->makeSelf();
        require(runtime && runtime.get() != proto.get() && !runtime->settled()
                && runtime->context().sessionDir == context.sessionDir && !proto->settled(),
                "family factory prototype could not create an independent runtime collector");
    };
    checkFactory.template operator()<HfnlCollector>(hub.hfnl);
    checkFactory.template operator()<LidarQ450x200Collector>(hub.q450);
    checkFactory.template operator()<LidarQ640x128Collector>(hub.q640);
    checkFactory.template operator()<SimCardCollector>(hub.sim);
    // 直接连接各 Handle 的公共信号，区分入口验型拒收与后续未连接拒收。
    const auto watch = [&](auto &device) {
        using Core = std::remove_reference_t<decltype(device)>;
        QObject::connect(&device, &Core::logMessage, &hub,
                         [&](const QString &text) { if (text.contains("Collector")) ++mismatches; });
    };
    watch(hub.hfnl.device());
    watch(hub.q450.device());
    watch(hub.q640.device());
    watch(hub.sim.device());
    for (std::size_t i = 0; i < cards.size(); ++i)
        for (std::size_t j = 0; j < cards.size(); ++j)
            if (i != j)
                require(!cards[i].get().begin(cards[j].get().collectorFor(1, {}), [](auto) { qFatal("rejected request completed"); }, {}),
                        "foreign DAQ collector accepted");
    require(mismatches == 12, "DAQ types or LidarQ sizes were not rejected at begin");
    // 云台族 begin 只收运动参数、由模板层造本型号 Collector，结构上不存在型号错配。
    static_assert(requires(GMBDeviceBase &g, const GMBMoveParameters &p) { g.begin(p, DoneFn<GMBCollector>{}, {}); });
}

// 在线替换只由准入权限决定；未完成的旧请求不交付，定时策略完全取新请求。
void onlineReplacement()
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = state->repeatData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    RoutingDAQ owner(audit);
    auto &core = owner.device();
    QString failure;
    QObject::connect(&core, &RoutingTestCore::logMessage, &owner,
                     [&](const QString &text) { failure = text; });
    using NoPrototype = std::shared_ptr<const RoutingCollector>;
    require(!core.start(NoPrototype{}, [](auto) {}, {}) && failure.contains(QStringLiteral("未连接")),
            "admission must precede null prototype validation");
    require(core.open(ProbeParams{state}) && spinUntil([&] { return core.isOpen(); }), "replacement open failed");
    const auto lock = std::make_shared<DeviceLock>(QStringLiteral("replacement"));
    const auto other = std::make_shared<DeviceLock>(QStringLiteral("other"));
    require(core.tryLock(lock), "replacement lock failed");
    // DAQ 仍走只读原型重载（启动时 makeSelf）。
    const auto proto = [](int ms) { return std::shared_ptr<const RoutingCollector>(std::make_shared<RoutingCollector>(ms, DAQContext{})); };
    int oldDone = 0, nextDone = 0;
    require(core.start(proto(200), [&](auto) { ++oldDone; }, lock), "first request failed");
    require(!core.start(NoPrototype{}, [](auto) {}, other) && failure.contains(QStringLiteral("占用")), "foreign lock bypassed admission");
    require(!core.start(NoPrototype{}, [](auto) {}, lock) && failure.contains(QStringLiteral("Collector")), "missing prototype not rejected");
    require(state->starts == 1, "rejected replacement sent commands");
    require(core.start(proto(1000), [&](auto) { ++nextDone; }, lock), "same lock replacement rejected");
    QElapsedTimer elapsed; elapsed.start();
    while (elapsed.elapsed() < 350) { QCoreApplication::processEvents(); QThread::msleep(1); }
    require(state->starts == 2 && oldDone == 0, "old timed request survived replacement");
    require(spinUntil([&] { return state->starts >= 3; }), "new timeout did not retry");
    state->allowData.release(); acquire(state->afterData);
    require(spinUntil([&] { return nextDone == 1 && audit->snapshot().size() == 1; }), "replacement result not delivered");
    require(oldDone == 0, "superseded request was delivered");
    core.releaseLock(lock);
    for (const bool sendSucceeds : {true, false})
    {
        require(core.start(proto(40), [](auto) {}, {}), "unlocked timed request failed");
        state->sendSucceeds = sendSucceeds;
        int canceled = 0;
        require(core.start(proto(NoWatchdogMs), [&](auto frame) { require(!frame, "unexpected untimed frame"); ++canceled; }, {}), "untimed replacement rejected after admission");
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
    auto audit = std::make_shared<ConsumeAudit>();
    RoutingDAQ device(audit);
    require(device.device().open(ProbeParams{state}) && spinUntil([&] { return device.device().isOpen(); }), "routing open failed");
    int done = 0, submitted = 0;
    QObject::connect(&device, &RoutingDAQ::submitted, &device, [&](const auto &) {
        require(QThread::currentThread() == device.thread(), "onConsume was not triggered on GUI");
        ++submitted;
    });
    require(!device.begin(SimCardCollector::createPrototype(1), [](auto) { qFatal("wrong type completed"); }, {}), "wrong type accepted");
    require(state->starts == 0, "wrong type sent a start command");
    const DAQContext context{WorldModel(10, 20), QDir("."), "old-completed-frame", true};
    require(device.begin(std::make_shared<RoutingCollector>(timedNext ? 1000 : 30, context), [&](auto frame) {
        require(frame && submitted == 1, "completion preceded onConsume"); ++done;
    }, {}), "old run failed");
    state->allowData.release();
    acquire(state->afterData); // 完成已排队，GUI 尚未执行。
    require(submitted == 0 && done == 0, "completion did not cross GUI queue");
    if (stopBeforeNext) device.device().stop({});
    require(device.begin(std::make_shared<RoutingCollector>(timedNext ? 30 : NoWatchdogMs), [](auto) {}, {}), "new run failed");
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
    require(frames[0]->context().sessionDir == context.sessionDir && frames[0]->context().sync
            && frames[0]->context().pose && frames[0]->context().saveRoot && frames[0]->constFrame() == "frame",
            "makeSelf lost frame context or payload");
    device.device().stop({});
    QCoreApplication::processEvents();
    require(submitted == 1 && audit->snapshot().size() == 1, "unfinished run consumed or completed frame duplicated");
}

void queuedCompletionsWatchdog()
{
    auto state = std::make_shared<ProbeState>();
    state->waitData = true;
    state->repeatData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    RoutingDAQ device(audit);
    require(device.device().open(ProbeParams{state}) && spinUntil([&] { return device.device().isOpen(); }), "queued completions open failed");
    int submitted = 0, done = 0;
    QObject::connect(&device, &RoutingDAQ::submitted, &device, [&](const auto &) { ++submitted; });
    for (int i = 0; i < 2; ++i)
    {
        const DAQContext context{{}, {}, QString::number(i), false};
        require(device.begin(std::make_shared<RoutingCollector>(1000, context), [&, i](auto frame) {
            require(frame && submitted == i + 1 && done == i,
                    "queued frames were lost, duplicated or notified before consumption");
            ++done;
            // 两次收包均已完成，首条消息见空槽；随后在完成回调中启动第三次采集。
            if (i == 0)
                require(device.begin(std::make_shared<RoutingCollector>(30), [](auto) {}, {}),
                        "completion callback could not start the next run");
        }, {}), "queued completion begin failed");
        state->allowData.release();
        acquire(state->afterData); // 不处理主线程事件，两条完成消息都留在队列。
    }
    require(submitted == 0 && done == 0 && state->starts == 2, "completion escaped the GUI queue");
    require(spinUntil([&] { return done == 2 && audit->snapshot().size() == 2; }), "queued frames not consumed");
    // 第二条旧消息见第三次采集仍在运行，必须保留其看门狗，使它能够重试。
    require(spinUntil([&] { return state->starts >= 4; }), "queued completion stopped the reentrant run watchdog");
    device.device().stop({});
    QCoreApplication::processEvents();
    const auto frames = audit->snapshot();
    require(submitted == 2 && done == 2 && frames.size() == 2
            && frames[0]->context().sessionDir == "0" && frames[1]->context().sessionDir == "1",
            "queued completions lost identity or consumed an unfinished retry");
}

void staleAttemptDoesNotConsume(bool replaceOnline = false)
{
    auto state = std::make_shared<ProbeState>(); state->waitData = true;
    auto audit = std::make_shared<ConsumeAudit>();
    auto gate = std::make_shared<FeedGate>();
    RoutingDAQ device(audit);
    require(device.device().open(ProbeParams{state}) && spinUntil([&] { return device.device().isOpen(); }), "stale attempt open failed");
    require(device.begin(std::make_shared<RoutingCollector>(30, DAQContext{}, gate), [](auto) {}, {}), "stale attempt begin failed");
    state->allowData.release(); acquire(gate->entered);
    if (replaceOnline)
        require(device.begin(std::make_shared<RoutingCollector>(NoWatchdogMs), [](auto) {}, {}), "online replacement of blocked attempt failed");
    else
        require(spinUntil([&] { return state->starts >= 2; }), "watchdog did not replace blocked attempt");
    gate->proceed.release(); acquire(state->afterData);
    device.device().stop({}); QCoreApplication::processEvents();
    require(audit->snapshot().empty(), "superseded attempt was consumed");
}

struct GroupAudit {
    std::weak_ptr<const DeviceLock> requestLock;
    bool returned = false, success = false;
    DeviceCoro run(LockRequest, RoutingDAQ &a, RoutingDAQ &b);
};
DeviceCoro GroupAudit::run(LockRequest, RoutingDAQ &a, RoutingDAQ &b)
{
    const auto lock = co_await HeldLock{};
    require(lock != nullptr, "pair lock failed");
    requestLock = lock;
    using Wait = RunAwaiter<DAQDeviceBase>;
    const auto frames = co_await Wait(lock, Wait::Orders{{a, a.collectorFor(1, {{}, {}, "A", false})},
                                                        {b, b.collectorFor(1, {{}, {}, "B", false})}});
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
    require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }), "pair open failed");
    GroupAudit audit;
    std::unique_ptr<DeviceCoro> group(new DeviceCoro(audit.run(LockRequest{"pair", {a.device(), b.device()}}, a, b)));
    sa->allowData.release(); acquire(sa->afterData); // A 已完成但消息未送达。
    if (mode == 0) { sb->allowData.release(); acquire(sb->afterData); }
    else if (mode == 1) b.stop(audit.requestLock.lock()); // B 失败，整组返回空。
    else if (mode == 3 || mode == 4) b.device().close(); // 关闭前同步撤单；A 已完成仍消费，B 关闭中才收到的帧不再消费。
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

struct NullCollectorAudit
{
    int returns = 0;
    bool success = true;
    template <typename FamilyT>
    DeviceCoro run(LockRequest, typename RunAwaiter<FamilyT>::Orders orders)
    {
        const auto lock = co_await HeldLock{};
        require(lock != nullptr, "null collector fixture failed to lock");
        const auto frames = co_await RunAwaiter<FamilyT>(lock, std::move(orders));
        ++returns;
        success = !frames.empty();
    }
};

static_assert(!std::is_constructible_v<DeviceCoro, std::coroutine_handle<DeviceCoro::promise_type>>);
static_assert(!std::is_default_constructible_v<DeviceCoro>);
static_assert(!std::is_copy_constructible_v<DeviceCoro> && !std::is_move_constructible_v<DeviceCoro>);

template <typename T>
constexpr bool fixedAwaiterIdentity = !std::is_copy_constructible_v<T> && !std::is_move_constructible_v<T>
    && !std::is_copy_assignable_v<T> && !std::is_move_assignable_v<T>;
static_assert(fixedAwaiterIdentity<RunAwaiter<DAQDeviceBase>>);
static_assert(fixedAwaiterIdentity<RunAwaiter<GMBDeviceBase>>);

void weakWaitLifetime()
{
    // 保留生产 Resumer 超过等待器寿命，确认回调既不保活结果，也不接收迟到结果。
    using Result = std::shared_ptr<int>;
    using Base = AwaiterBase<Result>;
    class Wait final : public Base
    {
    public:
        explicit Wait(Resumer &out) : Base({}), out_(out) {}
    private:
        bool onSuspend(const Resumer &resume) override { out_ = resume; return false; }
        Resumer &out_;
    };
    static_assert(fixedAwaiterIdentity<Wait>);
    Base::Resumer retained;
    std::weak_ptr<int> observed;
    {
        Wait wait(retained);
        require(!wait.await_suspend({}), "weak lifetime fixture unexpectedly suspended");
        auto data = std::make_shared<int>(42);
        observed = data;
        retained(std::move(data));
        require(!observed.expired(), "live wait did not retain its result");
    }
    require(observed.expired(), "retained resumer kept the destroyed wait result alive");
    auto late = std::make_shared<int>(43);
    observed = late;
    retained(std::move(late));
    require(observed.expired(), "late callback retained data after wait destruction");
    retained({});
    qInfo("PASS: non-copyable waiters, weak resumer lifetime and discarded late results");
}

struct CoroContractAudit
{
    int returns = 0;
    bool success = false;
    std::weak_ptr<const DeviceLock> requestLock;
    std::vector<std::shared_ptr<const DAQCollector>> results;

    DeviceCoro run(LockRequest request, RunAwaiter<DAQDeviceBase>::Orders orders)
    {
        require(request.devs.empty() && request.holder.isEmpty(), "promise retained a duplicate lock request");
        const auto lock = co_await HeldLock{};
        if (!lock) { ++returns; co_return; }
        require(lock->holder() == QStringLiteral("coro contracts"), "moved request lost its holder name");
        requestLock = lock;
        const auto frames = co_await RunAwaiter<DAQDeviceBase>(lock, std::move(orders));
        ++returns;
        success = !frames.empty();
        for (const auto &frame : frames) results.push_back(frame.result);
    }
};

struct SingleAwaiterAudit
{
    int returns = 0;
    bool success = false;
    std::weak_ptr<const DeviceLock> requestLock;

    DeviceCoro run(LockRequest, RoutingDAQ &card, std::shared_ptr<const DAQCollector> proto)
    {
        // 保留取锁等待器到函数末尾，确认它已交出份额；只有设备、promise 和此局部量持锁。
        HeldLock held;
        const auto lock = co_await held;
        require(lock && lock.use_count() == 3, "HeldLock retained an extra lock share after handoff");
        requestLock = lock;
        const auto frames = co_await RunAwaiter<DAQDeviceBase>(lock, card, std::move(proto));
        ++returns;
        success = !frames.empty();
        if (success)
            require(frames.size() == 1 && &frames.front().dev == &card && frames.front().result,
                    "single-device handoff lost the result or device association");
    }
};

void awaiterHandoffs()
{
    // 单设备构造既覆盖成功，也覆盖取消；请求留在等待器账本直到等待器销毁，协程参数不另保留。
    for (const bool cancel : {false, true})
    {
        auto state = std::make_shared<ProbeState>();
        state->waitData = state->repeatData = true;
        auto consumed = std::make_shared<ConsumeAudit>();
        RoutingDAQ card(consumed);
        require(card.device().open(ProbeParams{state}) && spinUntil([&] { return card.device().isOpen(); }), "single handoff open failed");
        auto proto = card.collectorFor(1, {});
        const std::weak_ptr<const DAQCollector> original = proto;
        SingleAwaiterAudit audit;
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(audit.run(
            LockRequest{"single handoff", {card.device()}}, card, std::move(proto))));
        require(!proto && !original.expired() && !group->done(), "single handoff lost its ledger request");
        {
            const auto token = audit.requestLock.lock();
            if (cancel)
                group.reset();
            else
            {
                state->allowData.release();
                acquire(state->afterData);
                require(spinUntil([&] { return audit.returns == 1 && consumed->snapshot().size() == 1; }),
                        "single handoff did not deliver completion");
            }
            require(audit.returns == 1 && audit.success == !cancel && !card.device().holder().has_value(), "single handoff exit changed");
            require(state->stops == (cancel ? 1 : 0), "single handoff stopped wrong request");
            token->ring();
            require(audit.returns == 1, "late cancellation resumed single handoff twice");
        }
        group.reset();
        require(audit.requestLock.expired() && original.expired(), "single handoff leaked its lock or request");
    }

    // 首个完成消息只回填份额，不调用任何成品的 settled；最后一次回填后，只有析构逐项检查。
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
    require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }),
            "completion aggregation open failed");
    auto qa = std::make_shared<std::atomic_int>(0), qb = std::make_shared<std::atomic_int>(0);
    bool submittedA = false;
    QObject::connect(&a, &RoutingDAQ::submitted, &a, [&](auto) { submittedA = true; });
    CoroContractAudit audit;
    DeviceCoro group(audit.run(LockRequest{QStringLiteral("coro contracts"), {a.device(), b.device()}}, {
        {a, std::make_shared<RoutingCollector>(NoWatchdogMs, DAQContext{}, nullptr, 0, qa)},
        {b, std::make_shared<RoutingCollector>(NoWatchdogMs, DAQContext{}, nullptr, 0, qb)}}));
    sa->allowData.release(); acquire(sa->afterData);
    require(spinUntil([&] { return submittedA; }), "first completion was not delivered");
    require(audit.returns == 0 && qa->load() == 0 && qb->load() == 0,
            "aggregation rechecked settled or finished before every result arrived");
    sb->allowData.release(); acquire(sb->afterData);
    require(spinUntil([&] { return audit.returns == 1; }) && audit.success && audit.results.size() == 2,
            "non-null results did not complete the batch");
    // 请求与结果分槽后，析构只看结果槽是否为空，汇总与析构都不再询问 settled。
    require(qa->load() == 0 && qb->load() == 0, "destructor or aggregation queried settled");
    qInfo("PASS: moved lock handoff, single-device success/cancel, ledger request lifetime, non-null aggregation, result-slot destructor");
}

void reusedCollectorInputs()
{
    // 新原型和已完成输入都必须撤掉本次新请求，而不是用输入的 settled 判定本次完成。
    for (const bool completedInput : {false, true})
    {
        auto state = std::make_shared<ProbeState>();
        state->waitData = state->repeatData = true;
        RoutingDAQ card(std::make_shared<ConsumeAudit>());
        require(card.device().open(ProbeParams{state}) && spinUntil([&] { return card.device().isOpen(); }), "reuse cancellation open failed");
        auto proto = std::make_shared<RoutingCollector>(NoWatchdogMs);
        if (completedInput) require(proto->feed(QByteArray("old frame"), RxTime{}), "reuse input did not complete");
        CoroContractAudit audit;
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(audit.run(
            LockRequest{QStringLiteral("coro contracts"), {card.device()}}, {{card, proto}})));
        require(!group->done() && state->starts == 1, "reuse request did not suspend");
        const auto token = audit.requestLock.lock();
        group.reset();
        require(audit.returns == 1 && !audit.success && !card.device().holder().has_value() && state->stops == 1,
                "reused input caused cancellation to leave a new request running");
        token->ring();
        require(audit.returns == 1 && state->stops == 1, "repeat cancellation changed the completed wait");
        require(card.begin(card.collectorFor(1, {}), [](auto) {}, {}), "canceled reuse still occupies device run slot");
        card.stop({});
        require(proto->settled() == completedInput, "input prototype was mutated during acquisition");
    }

    // 覆盖两项输入的新旧四种组合。先到 B 的结果不能把 A 的旧输入当作新结果。
    for (int completedMask = 0; completedMask < 4; ++completedMask)
    {
        auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
        sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
        auto ca = std::make_shared<ConsumeAudit>(), cb = std::make_shared<ConsumeAudit>();
        RoutingDAQ a(ca), b(cb);
        require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }),
                "reuse pair open failed");
        auto pa = std::make_shared<RoutingCollector>(NoWatchdogMs);
        auto pb = std::make_shared<RoutingCollector>(NoWatchdogMs);
        if (completedMask & 1) require(pa->feed(QByteArray("old A"), RxTime{}), "A input did not complete");
        if (completedMask & 2) require(pb->feed(QByteArray("old B"), RxTime{}), "B input did not complete");
        CoroContractAudit audit;
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(audit.run(
            LockRequest{QStringLiteral("coro contracts"), {a.device(), b.device()}}, {{a, pa}, {b, pb}})));
        sb->allowData.release(); acquire(sb->afterData);
        QCoreApplication::sendPostedEvents(&b.device(), QEvent::MetaCall);
        require(!group->done() && audit.returns == 0 && a.device().holder().has_value() && b.device().holder().has_value() && ca->snapshot().empty(),
                "old input caused a batch to complete before A delivered its new result");
        sa->allowData.release(); acquire(sa->afterData);
        require(spinUntil([&] { return audit.returns == 1 && ca->snapshot().size() == 1 && cb->snapshot().size() == 1; }),
                "new results did not complete the reused-input batch");
        require(group->done() && audit.success && audit.results.size() == 2 && !a.device().holder().has_value() && !b.device().holder().has_value(),
                "completed reused-input batch did not release locks");
        require(audit.results[0] == ca->snapshot()[0] && audit.results[1] == cb->snapshot()[0]
                    && audit.results[0].get() != pa.get() && audit.results[1].get() != pb.get(),
                "awaiter returned old inputs instead of the newly consumed results");
        require(sa->stops == 0 && sb->stops == 0, "normal completion sent an unnecessary stop");
        require(pa->settled() == bool(completedMask & 1) && pb->settled() == bool(completedMask & 2),
                "reuse changed prototype completion state");
    }

    // 已完成原型启动 A 后，B 拒收仍须撤掉 A 的新请求。
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
    require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }),
            "reuse rejection open failed");
    auto proto = std::make_shared<RoutingCollector>(NoWatchdogMs);
    require(proto->feed(QByteArray("old frame"), RxTime{}), "rejection input did not complete");
    CoroContractAudit audit;
    DeviceCoro rejected(audit.run(LockRequest{QStringLiteral("coro contracts"), {a.device(), b.device()}}, {{a, proto}, {b, {}}}));
    require(rejected.done() && audit.returns == 1 && !audit.success && sa->starts == 1 && sa->stops == 1
                && sb->starts == 0 && !a.device().holder().has_value() && !b.device().holder().has_value(), "partial rejection did not cancel reused-input request");
    qInfo("PASS: fresh/settled input cancellation, four batch combinations, new-result identity and partial rejection");
}

void coroutineContracts()
{
    weakWaitLifetime();
    // 同一真实 Device/Handle 链：排队完成、析构取消后迟到完成、空名单不挂起。
    for (int mode = 0; mode < 3; ++mode)
    {
        auto state = std::make_shared<ProbeState>();
        state->waitData = state->repeatData = true;
        auto consumed = std::make_shared<ConsumeAudit>();
        RoutingDAQ card(consumed);
        require(card.device().open(ProbeParams{state}) && spinUntil([&] { return card.device().isOpen(); }), "coro fixture did not open");
        CoroContractAudit audit;
        RunAwaiter<DAQDeviceBase>::Orders orders;
        if (mode != 2) orders.push_back({card, card.collectorFor(1, {})});
        auto group = std::unique_ptr<DeviceCoro>(new DeviceCoro(
            audit.run(LockRequest{QStringLiteral("coro contracts"), {card.device()}}, std::move(orders))));
        if (mode == 2)
        {
            require(group->done() && audit.returns == 1 && !audit.success && state->starts == 0,
                    "empty batch did not return once without starting");
        }
        else
        {
            require(!group->done() && audit.returns == 0 && card.device().holder().has_value(), "accepted request did not suspend");
            auto token = audit.requestLock.lock();
            require(token != nullptr, "accepted request lost its token");
            state->allowData.release();
            acquire(state->afterData); // 完成已从 worker 排队，GUI 尚未处理。
            require(audit.returns == 0, "completion bypassed the GUI queue");
            if (mode == 1)
            {
                group.reset();
                require(audit.returns == 1 && !audit.success && !card.device().holder().has_value(), "destructor cancellation did not finish");
            }
            require(spinUntil([&] { return audit.returns == 1 && consumed->snapshot().size() == 1; }),
                    "completion or consumption lost after cancellation");
            require(audit.success == (mode == 0), "queued completion changed cancellation result");
            if (group) require(group->done(), "completed coroutine did not reach final suspend");
            token->ring();
            token->ring();
            require(audit.returns == 1, "repeated cancellation resumed a completed wait");
        }
        group.reset();
        QCoreApplication::processEvents();
        require(!card.device().holder().has_value() && audit.returns == 1 && audit.requestLock.expired(),
                "coroutine destruction leaked a lock or resumed twice");
    }

    // 请求名单已移动后，第二台锁失败仍须归还第一台，不动原持有者。
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
    require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }),
            "partial-lock fixture did not open");
    const auto owner = std::make_shared<DeviceLock>(QStringLiteral("original owner"));
    require(b.device().tryLock(owner), "partial-lock fixture did not reserve B");
    CoroContractAudit audit;
    {
        DeviceCoro rejected(audit.run(LockRequest{QStringLiteral("coro contracts"), {a.device(), b.device()}}, {}));
        require(rejected.done() && !rejected.locked() && audit.returns == 1 && !a.device().holder().has_value()
                    && b.device().holder().has_value() && b.device().holder() == owner->holder() && sa->starts == 0 && sb->starts == 0,
                "moved request failed to roll back only its own partial locks");
    }
    b.device().releaseLock(owner);
    require(!b.device().holder().has_value(), "original owner failed to release B");
    qInfo("PASS: moved lock request, queued completion, destructor cancellation, late callbacks, empty batch, partial-lock rollback");
}

void nullCollectorCleanup()
{
    using Wait = RunAwaiter<DAQDeviceBase>;
    // 单个空请求、先启动 A 再拒收 B、先拒收 B 因而不启动 A。
    for (int mode = 0; mode < 3; ++mode)
    {
        auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
        sa->waitData = sb->waitData = true;
        sa->repeatData = sb->repeatData = true; // 关闭只唤醒退出，不产生意外完成帧。
        auto aa = std::make_shared<ConsumeAudit>(), ab = std::make_shared<ConsumeAudit>();
        RoutingDAQ a(aa), b(ab);
        require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }),
                "null collector fixture failed to open");
        Wait::Orders orders;
        if (mode == 0) orders.push_back({a, {}});
        else
        {
            if (mode == 2) orders.push_back({b, {}});
            orders.push_back({a, a.collectorFor(1, {})});
            if (mode == 1) orders.push_back({b, {}});
        }
        NullCollectorAudit audit;
        {
            DeviceCoro group(audit.run<DAQDeviceBase>(LockRequest{"null collector", {a.device(), b.device()}}, std::move(orders)));
            require(group.done() && audit.returns == 1 && !audit.success,
                    "null collector rejection did not return failure exactly once");
            require(!a.device().holder().has_value() && !b.device().holder().has_value(), "null collector rejection retained locks");
        }
        QCoreApplication::processEvents();
        const int expectedA = mode == 1 ? 1 : 0;
        require(sa->starts == expectedA && sa->stops == expectedA && sb->starts == 0 && sb->stops == 0,
                "null collector rollback did not stop exactly the started request");
        require(audit.returns == 1 && aa->snapshot().empty() && ab->snapshot().empty(),
                "null collector rejection resumed twice or consumed unfinished data");
    }

    // 云台族经真实 begin 拒绝不合型号的参数（俯仰越出 0~90°），并正常退出等待器和释放锁。
    SimGimbalDevice gimbal{nullptr};
    require(gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault)
                && spinUntil([&] { return gimbal.device().isOpen(); }), "null gimbal fixture failed to open");
    NullCollectorAudit gimbalAudit;
    DeviceCoro movement(gimbalAudit.run<GMBDeviceBase>(LockRequest{"null gimbal", {gimbal.device()}}, {{gimbal, GMBMoveParameters{PanTiltModel(0, -45), {}, {}}}}));
    require(movement.done() && gimbalAudit.returns == 1 && !gimbalAudit.success && !gimbal.device().holder().has_value(),
            "null gimbal collector did not reject and release its lock");

    // 拒收收尾必须出示原令牌，不能撤掉另一个持有者的在途任务。
    auto sa = std::make_shared<ProbeState>(), sb = std::make_shared<ProbeState>();
    sa->waitData = sb->waitData = sa->repeatData = sb->repeatData = true;
    RoutingDAQ a(std::make_shared<ConsumeAudit>()), b(std::make_shared<ConsumeAudit>());
    require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }),
            "foreign lock fixture failed to open");
    auto owner = std::make_shared<DeviceLock>(QStringLiteral("original owner"));
    int cancellations = 0;
    require(a.device().tryLock(owner) && a.begin(a.collectorFor(1, {}), [&](auto frame) {
        require(!frame, "foreign lock fixture unexpectedly completed");
        ++cancellations;
    }, owner), "foreign lock fixture failed to start");
    NullCollectorAudit foreignAudit;
    {
        DeviceCoro rejected(foreignAudit.run<DAQDeviceBase>(LockRequest{"other owner", {b.device()}}, {{a, {}}}));
        require(rejected.done() && foreignAudit.returns == 1 && !foreignAudit.success,
                "foreign null request failed to return rejection");
    }
    require(a.device().holder().has_value() && a.device().holder() == owner->holder() && !b.device().holder().has_value()
                && sa->starts == 1 && sa->stops == 0 && cancellations == 0,
            "null collector cleanup canceled another owner's request");
    a.stop(owner);
    a.device().releaseLock(owner);
    require(sa->stops == 1 && cancellations == 1 && !a.device().holder().has_value(),
            "original owner could not cancel its surviving request");
    qInfo("PASS: null DAQ/GMB rejection, partial-start rollback, no unfinished consumption, foreign lock preserved");
}

void teardownSendFailures()
{
    // 在线发送失败、先关闭连接再撤单、预析构先停 Handle：均须完成且仅完成一次本地撤销。
    for (int mode = 0; mode < 3; ++mode)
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
                         [&](const QString &message) { logs.push_back(message); });
        require(device->device().open(ProbeParams{state}) && spinUntil([&] { return device->device().isOpen(); }), "teardown probe open failed");
        int canceled = 0;
        const auto done = [&](auto frame) { require(!frame, "failed stop returned a completed frame"); ++canceled; };
        const auto proto = std::make_shared<ProbeCollector>(QList<QByteArray>{"stop"});
        require(device->device().start(proto, done, {}), "teardown probe start failed");
        logs.clear();
        if (mode == 0) state->sendSucceeds = false;
        if (mode == 1) device->device().close();
        if (mode == 2) device.reset();
        else
        {
            device->device().stop({});
            device->device().stop({});
        }
        const auto failure = mode == 0 ? QStringLiteral("测试传输发送失败") : QStringLiteral("设备未连接，无法发送数据");
        require(canceled == 1 && logs.count(failure) == (mode == 0 ? 1 : 0) && state->stops == 1,
                "failed stop skipped cancellation or duplicated its failure report");
        if (device) device.reset();
        QCoreApplication::processEvents();
        require(canceled == 1 && logs.count(failure) == (mode == 0 ? 1 : 0), "disconnect or destruction canceled twice");
    }
}

void synchronousConnectionCleanup(bool oldHasRun, bool replaceConnection)
{
    auto audit = std::make_shared<ConsumeAudit>();
    int oldCanceled = 0, newCanceled = 0, oldRang = 0, newRang = 0;
    RoutingDAQ device(audit);
    const auto openWithoutEvents = [&] {
        auto transport = std::make_shared<ProbeState>();
        transport->waitData = true;
        transport->repeatData = true; // close 唤醒后直接退出，不交付测试数据。
        require(device.device().open(ProbeParams{transport}), "queued-cleanup open rejected");
        acquire(transport->loopEntered);
        require(device.device().isOpen(), "connection not published before loop");
        return transport;
    };
    openWithoutEvents();
    QCoreApplication::sendPostedEvents(&device.device(), QEvent::MetaCall);
    auto oldLock = std::make_shared<DeviceLock>(QStringLiteral("old task"));
    oldLock->arm([&] { ++oldRang; });
    require(device.device().tryLock(oldLock), "old task lock rejected");
    if (oldHasRun)
        require(device.begin(std::make_shared<RoutingCollector>(NoWatchdogMs), [&](auto frame) {
            require(!frame && QThread::currentThread() == device.thread(), "close result not canceled on owner thread");
            ++oldCanceled;
        }, oldLock), "old task rejected");
    if (replaceConnection)
        openWithoutEvents(); // 参数变化直接重连，占用不能阻止这条强制通道。
    else
        device.device().close();
    require(device.device().isOpen() == replaceConnection && !device.device().holder().has_value()
            && oldCanceled == (oldHasRun ? 1 : 0) && oldRang == 1,
            "connection change did not synchronously clean old run and lock");
    QSignalSpy status(&device.device(), &RoutingTestCore::lockChanged);
    QCoreApplication::sendPostedEvents(&device.device(), QEvent::MetaCall);
    require(!device.device().holder().has_value() && oldCanceled == (oldHasRun ? 1 : 0) && oldRang == 1,
            "queued status update changed already settled old run");
    require(status.count() == 0, "connection completion must not pretend to change the lock");
    const auto next = openWithoutEvents();
    QCoreApplication::sendPostedEvents(&device.device(), QEvent::MetaCall); // 正常用法：先处理完连接变化，再下单。
    auto newLock = std::make_shared<DeviceLock>(QStringLiteral("new task"));
    newLock->arm([&] { ++newRang; });
    require(device.device().tryLock(newLock), "new task lock rejected after queued cleanup");
    require(device.begin(std::make_shared<RoutingCollector>(30), [&](auto frame) {
        require(!frame, "unfinished new task unexpectedly completed");
        ++newCanceled;
    }, newLock), "new task rejected after queued cleanup");
    require(next->starts == 1 && newCanceled == 0, "new task did not start");
    require(spinUntil([&] { return next->starts >= 2; }), "new watchdog did not retry after normal reconnect");
    require(newCanceled == 0 && newRang == 0 && audit->snapshot().empty(), "unfinished new task canceled or consumed");
    device.device().close();
    device.device().close();
    QCoreApplication::sendPostedEvents(&device.device(), QEvent::MetaCall);
    require(newCanceled == 1 && newRang == 1 && !device.device().holder().has_value(), "repeated close did not cancel exactly once");
}

void reconnectBeforeQueuedStatus(bool timedNext)
{
    // AboutToRelease 已同步处理；排队的旧 Released 不得撤销新单。
    auto audit = std::make_shared<ConsumeAudit>();
    int canceled = 0, rang = 0;
    RoutingDAQ device(audit);
    const auto openWithoutEvents = [&] {
        auto transport = std::make_shared<ProbeState>();
        transport->waitData = transport->repeatData = true;
        require(device.device().open(ProbeParams{transport}), "late-disconnect open rejected");
        acquire(transport->loopEntered);
        return transport;
    };
    openWithoutEvents();
    QCoreApplication::sendPostedEvents(&device.device(), QEvent::MetaCall);
    device.device().close();
    const auto next = openWithoutEvents();
    auto lock = std::make_shared<DeviceLock>(QStringLiteral("new task before old notification"));
    lock->arm([&] { ++rang; });
    require(device.device().tryLock(lock), "new connection not admitted before old notification");
    require(device.begin(std::make_shared<RoutingCollector>(timedNext ? 30 : NoWatchdogMs), [&](auto frame) {
        require(!frame, "unfinished task unexpectedly completed");
        ++canceled;
    }, lock), "late-disconnect new task rejected");
    require(next->starts == 1 && canceled == 0, "new task did not precede old notification");
    QCoreApplication::sendPostedEvents(&device.device(), QEvent::MetaCall);
    require(device.device().isOpen() && device.device().holder().has_value() && canceled == 0 && rang == 0 && next->stops == 0,
            "old status notification canceled new task");
    QTest::qWait(60);
    require((timedNext ? next->starts >= 2 : next->starts == 1) && canceled == 0 && audit->snapshot().empty(),
            "new watchdog or task was disturbed by old status notification");
    device.device().close();
    require(canceled == 1 && rang == 1 && next->stops == 1, "new task did not close exactly once");
}

void manualSendFailures()
{
    QStringList serialLogs;
    CallbackHandle<PelcoDHandle> serial([](const QByteArray &, const RxTime) {});
    QObject::connect(&serial, &PelcoDHandle::logMessage, &serial,
                     [&](const QString &message) { serialLogs.push_back(message); });
    require(!serial.send(QByteArray("bad")) && serialLogs.size() == 1
            && serialLogs.front().contains(QStringLiteral("指令长度错误")),
            "serial malformed command did not report its own failure");
    require(!serial.send(SqafVocab::buildQueryPan()) && serialLogs.size() == 2
            && serialLogs.back().contains(QStringLiteral("设备未连接")),
            "serial connection failure was missing or duplicated");

    QStringList simulatedLogs;
    SimGimbalDevice gimbal{nullptr};
    auto *source = &gimbal.device();
    require(source != nullptr, "virtual command log source missing");
    QObject::connect(source, &SimGimbalHandle::logMessage, &gimbal,
                     [&](const QString &message) { simulatedLogs.push_back(message); });
    const auto admissionFailure = QStringLiteral("设备未连接或正被占用，指令未下发");
    require(!gimbal.issueStop() && simulatedLogs == QStringList{admissionFailure},
            "offline command admission was not rejected exactly once");
    std::atomic<bool> ready{false}, readyWasOpen{false};
    QObject::connect(source, &SimGimbalHandle::connectionChanged, &gimbal, [&](const HandleCore::ResourcePhase phase) {
        if (phase != HandleCore::ResourcePhase::Acquired) return;
        readyWasOpen = source->isOpen(); // 直接在发射点核查，不让主线程排队掩盖通知过早。
        ready = true;
    }, Qt::DirectConnection);
    gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(spinUntil([&] { return ready.load(); }) && readyWasOpen, "connection was announced before publication");
    const auto owner = std::make_shared<DeviceLock>(QStringLiteral("send probe"));
    require(gimbal.device().tryLock(owner), "send admission lock failed");
    simulatedLogs.clear();
    require(!gimbal.issueStop() && simulatedLogs == QStringList{admissionFailure},
            "occupied command admission was not rejected exactly once");
    gimbal.device().releaseLock(owner);
    simulatedLogs.clear();
    require(!source->SimGimbalHandle::send(QByteArray("bad")) && simulatedLogs.size() == 1
            && simulatedLogs.front().contains(QStringLiteral("指令格式错误")),
            "virtual malformed command did not report its own failure");
    require(gimbal.issueGoTo(10, 20, {}) && gimbal.issueStop() && simulatedLogs.size() == 1,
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
    static_assert(std::same_as<decltype(std::declval<const DeviceLock &>().holder()), const QString &>);
    SimGimbalDevice a{nullptr}, b{nullptr};
    require(a.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault)
                && b.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault)
                && spinUntil([&] { return a.device().isOpen() && b.device().isOpen(); }), "holder fixture failed to open");
    QString name = QStringLiteral("shared task");
    auto owner = std::make_shared<DeviceLock>(name);
    name = QStringLiteral("edited UI draft");
    int rings = 0;
    owner->arm([&] { ++rings; });
    require(a.device().tryLock(owner) && b.device().tryLock(owner)
                && a.device().holder() == QStringLiteral("shared task") && b.device().holder() == a.device().holder()
                && a.device().holder().has_value() && b.device().holder().has_value()
                && a.device().property("holder").toString() == owner->holder(),
            "devices did not expose the holder captured by their shared token");
    const auto other = std::make_shared<DeviceLock>(QStringLiteral("other task"));
    require(!b.device().tryLock(other) && !b.device().tryLock({}), "foreign or empty token replaced an occupied lock");
    b.device().releaseLock(other);
    require(b.device().holder() == owner->holder(), "rejected operation changed the token holder");

    const std::weak_ptr<const DeviceLock> observed = owner;
    owner.reset(); // 两台设备继续共同持有名称及令牌。
    auto held = observed.lock();
    require(held != nullptr, "devices failed to retain their token");
    a.device().releaseLock(held);
    require(!a.device().holder().has_value() && b.device().holder() == held->holder() && rings == 1,
            "releasing one device erased the other device's holder");
    require(a.device().tryLock({}) && !a.device().holder().has_value(), "empty token created occupancy");
    b.device().close();
    QCoreApplication::sendPostedEvents(&b.device(), QEvent::MetaCall);
    require(!b.device().holder().has_value() && rings == 2
                && held->holder() == QStringLiteral("shared task"),
            "closing a device changed the surviving token's holder");
    held.reset();
    require(observed.expired(), "token survived its final owning share");
    a.device().close();
    qInfo("PASS: holder belongs to shared lock, immutable name, partial release and final lifetime");
}

void mountingLockChecks()
{
    SimGimbalDevice gimbal{nullptr};
    GMBDeviceBase &family = gimbal;
    const DeviceBase &device = family.device();
    const auto owner = std::make_shared<DeviceLock>(QStringLiteral("mounting test"));
    const auto other = std::make_shared<DeviceLock>(QStringLiteral("other task"));
    int changed = 0;
    QStringList mountingLogs;
    auto *logSource = &gimbal.device();
    QObject::connect(logSource, &SimGimbalHandle::logMessage, &gimbal, [&](const QString &message) {
        if (message.contains(QStringLiteral("安装标定"))) mountingLogs.push_back(message);
    });
    QObject::connect(&gimbal, &SimGimbalDevice::mountingChanged, &gimbal, [&] { ++changed; });

    require(device.lockMatches({}) && !device.canEngage({}), "offline lock levels conflated");
    require(family.setMounting(WorldModel(10, 0), {}) && changed == 1, "offline mounting rejected");
    gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(spinUntil([&] { return gimbal.device().isOpen(); }) && device.canEngage({}), "connected device cannot engage");
    require(gimbal.device().tryLock(owner), "mounting owner failed to lock");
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
    gimbal.device().releaseLock(owner);
    require(device.lockMatches({}) && device.canEngage({})
            && family.setMounting(WorldModel(40, 0), {}) && changed == 3, "mounting remained locked after release");
    require(mountingLogs.size() == 2, "C++ mounting success unexpectedly emitted a UI operation log");
    gimbal.close();
    require(spinUntil([&] { return !gimbal.device().isOpen(); }) && device.lockMatches({}) && !device.canEngage({}),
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
    gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(card.device().open(ProbeParams{state}) && spinUntil([&] { return card.device().isOpen() && gimbal.device().isOpen(); }), "page devices not connected");
    for (auto *owner : pages)
    {
        owner->start(&gimbal, {&card}, QList<double>(owner->beamCount(), 0.0), 0.0, 1, 2, false, {}, {});
        require(owner->running() && gimbal.device().holder() == owner->displayName() && card.device().holder() == owner->displayName(),
                "page did not start with its own lock identity");
        for (auto *peer : pages)
        {
            if (peer == owner) continue;
            peer->start(&gimbal, {&card}, QList<double>(peer->beamCount(), 0.0), 0.0, 1, 2, false, {}, {});
            require(!peer->running() && owner->running(), "page conflict disrupted existing task");
            peer->stop();
            require(owner->running(), "stopping an idle page canceled another page");
        }
        owner->stop();
        require(!owner->running() && !card.device().holder().has_value() && !gimbal.device().holder().has_value(), "page stop did not release devices");
        require(owner->start(&gimbal, {&card}, QList<double>(owner->beamCount(), 0.0), 0.0, 1, 2, false, {}, {}),
                "page restart for device cancellation failed");
        QSignalSpy finished(owner, &TaskBase::runChanged);
        card.device().close();
        require(!owner->running() && spinUntil([&] { return finished.count() > 0; })
                && owner->property("phaseText").toString() == QStringLiteral("空闲"),
                "coroutine cancellation did not notify the task UI without device status forwarding");
        require(card.device().open(ProbeParams{state}) && spinUntil([&] { return card.device().isOpen(); }),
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
    require(gimbal.paramsFor(gimbal.gimbalOf(WorldModel(180, 10)), std::chrono::seconds(2), {})
            && !gimbal.paramsFor(gimbal.gimbalOf(WorldModel(0, 10)), std::chrono::seconds(2), {}),
            "preflight fixture does not straddle physical travel");
    gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(card.device().open(ProbeParams{receive}) && spinUntil([&] { return gimbal.device().isOpen() && card.device().isOpen(); }), "preflight devices offline");
    for (TaskBase *task : std::array<TaskBase *, 3>{&fixed, &cycle, &snake})
    {
        task->addGimbal(&gimbal); task->addCard(&card);
        SimGimbalDevice unknownMount(nullptr);
        RoutingDAQ unknownCard(std::make_shared<ConsumeAudit>());
        static_assert(!std::is_convertible_v<QObject *, GMBDeviceBase *>);
        static_assert(!std::is_convertible_v<DAQDeviceBase *, GMBDeviceBase *>);
        static_assert(!std::is_convertible_v<GMBDeviceBase *, DAQDeviceBase *>);
        const QList<double> valid(task->beamCount(), 180.0);
        // 云台族基不是 QObject：任务以设备对象入参，在 C++ 内交叉转换验族。
        const auto attempt = [&](QObject *mount, QList<DAQDeviceBase *> cards, int hold, bool save, QUrl folder) {
            return task->start(mount, cards, valid, 10.0, 1, hold, save, folder, {});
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
        require(!gimbal.device().holder().has_value() && !card.device().holder().has_value() && receive->starts == 0,
                "rejected launch acquired devices or issued acquisition");
        QList<double> world(task->beamCount(), 180.0);
        world.back() = 0.0;
        require(!task->start(&gimbal, {&card}, world, 10.0, 1, 2, false, {}, {}) && !task->running() && !gimbal.device().holder().has_value() && !card.device().holder().has_value(),
                "out-of-travel task was not rejected before running");
        require(receive->starts == 0, "preflight dispatched acquisition before checking all beams");
        require(!task->start(&gimbal, {&card}, {}, 10.0, 1, 2, false, {}, {}) && !task->start(&gimbal, {&card}, world, std::numeric_limits<double>::quiet_NaN(), 1, 2, false, {}, {}),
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
    gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(card.device().open(ProbeParams{receive}) && spinUntil([&] { return card.device().isOpen() && gimbal.device().isOpen(); }),
            "destruction test devices not connected");
    require(task->start(&gimbal, {&card}, QList<double>(task->beamCount(), 0.0), 0.0, 1, 2, false, {}, {}) && task->running(), "destruction test did not start");
    if (acquiring)
        require(spinUntil([&] { return receive->starts == 1; }), "destruction test did not reach acquisition");
    QPointer<TaskBase> weak(task.get());
    task.reset();
    require(weak.isNull() && !card.device().holder().has_value() && !gimbal.device().holder().has_value() && audit->snapshot().empty(),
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
    task.addGimbal(&gimbal); task.addCard(&card);
    card.setObjectName("RoutingCard");
    gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(card.device().open(ProbeParams{receive}) && spinUntil([&] { return card.device().isOpen() && gimbal.device().isOpen(); }), "task devices not connected");
    QObject::connect(&card, &RoutingDAQ::submitted, &task, [&](const auto &) { task.stop(); });
    require(task.start(&gimbal, {&card}, {0.0}, 0.0, 1, 2, true, QUrl::fromLocalFile(QDir::currentPath()), {}), "real TaskBase rejected valid plan");
    require(spinUntil([&] { return receive->starts == 1; }), "real TaskBase did not reach acquisition");
    receive->allowData.release(); acquire(receive->afterData);
    require(spinUntil([&] { return !task.running() && audit->snapshot().size() == 1; }), "task stop lost completed frame");
    const auto frame = audit->snapshot().front();
    require(frame->context().pose && frame->context().saveRoot && !frame->context().sync
            && frame->context().sessionDir == AcqSaver::sessionDir(task.startedAt(), card.objectName()),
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
    QString lastPhase;
    int lastBeam = -2, lastCount = -1;
    QObject::connect(&task, &TaskBase::runChanged, &task, [&] {
        if (!task.running()) return;
        const auto phase = task.property("phaseText").toString();
        const int beam = task.property("currentBeam").toInt();
        const int count = task.property("deliveredText").toString().section(' ', 0, 0).toInt();
        if (phase == lastPhase && beam == lastBeam && count == lastCount) return;
        lastPhase = phase; lastBeam = beam; lastCount = count;
        if (phase == QStringLiteral("转台前往")) moved.push_back(beam);
        if (phase == QStringLiteral("采集中")) { acquired.push_back(beam); delivered.push_back(count); }
    });
    gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    require(a.device().open(ProbeParams{sa}) && b.device().open(ProbeParams{sb}) && spinUntil([&] { return a.device().isOpen() && b.device().isOpen() && gimbal.device().isOpen(); }),
            "sequence devices not connected");
    for (Task *item : {&task, &contender})
    {
        item->addGimbal(&gimbal); item->addCard(&a); item->addCard(&b);
    }
    bool save = true;
    int accum = 7;
    QUrl folder = QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("任务 快照+#%/首轮")));
    const auto originalFolder = folder.toLocalFile();
    QList<DAQDeviceBase *> selected{&a, &b};
    require(gimbal.setMounting(WorldModel(30, 0), {}), "sequence mounting setup failed");
    QList<double> worldAzimuths;
    for (int i = 0; i < task.beamCount(); ++i) worldAzimuths << 30.0 + i;
    double worldElevation = 0.0;
    const auto start = [&] { return task.start(&gimbal, selected, worldAzimuths, worldElevation, accum, 2, save, folder, {}); };
    require(start() && a.device().holder().has_value(), "sequence start failed");
    require(!contender.start(&gimbal, {&a, &b}, worldAzimuths, worldElevation, 1, 2, false, {}, {}) && !contender.running(), "competing task acquired occupied devices");
    require(task.running() && a.device().holder().has_value(), "rejected contender disrupted running task");
    // 运行期间修改下次参数，当前协程仍须沿开始时的计划/保存快照采集。
    worldAzimuths[0] = 47.0;
    worldElevation = 5.0;
    save = false;
    accum = 11;
    folder = QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("任务 快照+#%/下轮")));
    selected = {&b};
    QString session = task.startedAt().toString("yyyyMMdd_HHmmss");
    QString nextSessionMin, nextSessionMax;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        const int count = static_cast<int>(i) + 1;
        require(spinUntil([&] { return sa->starts == count && sb->starts == count; }), "sequence did not acquire next beam");
        require(acquired.size() == i + 1 && acquired.back() == expected[i] && delivered.back() == count - 1,
                "beam sequence or successful delivery count differs");
        sa->allowData.release(); acquire(sa->afterData);
        require(spinUntil([&] { return aa->snapshot().size() == i + 1; }), "completed A missing from worker");
        require(ab->snapshot().size() == i && acquired.size() == i + 1 && task.running(),
                "task advanced before all cards completed");
        const auto frameA = aa->snapshot().back();
        require(frameA->context().pose && frameA->context().saveRoot
                && frameA->context().sync == syncs[i] && frameA->accumulation == 7
                && frameA->context().saveRoot->absolutePath() == originalFolder, "A lost launch snapshot context");
        require(PanTiltModel::distance(gimbal.gimbalOf(*frameA->context().pose),
                                      PanTiltModel(expected[i], 0)) < 0.1, "wrong beam pose delivered to worker");
        const QString currentSession = frameA->context().sessionDir.chopped(2); // 去掉 _A。
        if (i != 0 && syncs[i - 1])
        {
            require(currentSession != session && currentSession >= nextSessionMin && currentSession <= nextSessionMax,
                    "session did not change at completed endpoint");
            session = currentSession;
        }
        else require(currentSession == session, "session changed before endpoint group completed");
        nextSessionMin = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
        sb->allowData.release(); acquire(sb->afterData);
        require(spinUntil([&] {
            return ab->snapshot().size() == i + 1
                && (std::is_same_v<Task, FixedTask> ? acquired.size() == i + 2 : moved.size() == i + 2);
        }), "task did not advance after whole group completed");
        nextSessionMax = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
        const auto frameB = ab->snapshot().back();
        require(frameB->context().sync == syncs[i] && frameB->context().sessionDir == session + "_B",
                "cards disagree about sync or session");
    }
    if (std::is_same_v<Task, FixedTask>)
        require(moved == std::vector<int>{0}, "fixed task moved more than once");
    else
        require(std::equal(expected.begin(), expected.end(), moved.begin()), "move order differs from acquisition order");
    // 定点此时在等下一次采集，另外两种在移动；停止不得提交未完成的下一束。
    task.stop();
    require(!task.running() && !a.device().holder().has_value() && b.device().holder() == std::nullopt && gimbal.device().holder() == std::nullopt,
            "stop did not cancel current wait and release every lock");
    const auto completed = expected.size();
    require(aa->snapshot().size() == completed && ab->snapshot().size() == completed, "stop consumed unfinished beam");

    // 同一对象重启必须重新从 0 开始，初始 0 不同步；A 已完成但 GUI 未收报时取消/失败仍需消费。
    moved.clear(); acquired.clear(); delivered.clear();
    lastPhase.clear(); lastBeam = -2; lastCount = -1;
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
        b.device().close(); // 断开 B：整组失败，但 A 已完成。
    else
        task.stop();
    require(spinUntil([&] { return !task.running() && aa->snapshot().size() == completed + 1; }),
            "cancel/failure lost completed A");
    require(aa->snapshot().back()->accumulation == 11 && aa->snapshot().back()->context().saveRoot
            && aa->snapshot().back()->context().saveRoot->absolutePath() == folder.toLocalFile(),
            "restart did not adopt the new accumulation and folder snapshot");
    require(!aa->snapshot().back()->context().sync && ab->snapshot().size() == completed,
            "restart initial beam synced or unfinished B was consumed");
    require(a.device().holder() == std::nullopt && b.device().holder() == std::nullopt && gimbal.device().holder() == std::nullopt, "failure left device locks held");
    qInfo("PASS: task type %s, %zu beams, sync/session boundaries, lock rejection, cancel and restart",
          task.metaObject()->className(), completed);
}

// 用真实铭辰工厂成帧、受控 Handle 代替硬件，检查三种真实协程的启动参数边界。
// 与铭辰 makeMoveCollector 相同：先经真实 paramsFor 校验量化，再用协议词典成帧。
std::shared_ptr<McztCollector> mcztCollector(const McztDevice &model, const GMBMoveParameters &draft)
{
    const auto p = model.paramsFor(draft.target, draft.hold, draft.speeds);
    if (!p) return {};
    return McztCollector::create(p->target, McztConfig::angleTol, p->hold,
        McztVocab::startOf(McztPanMeta::position(p->target.pan(), p->speeds->pan),
                           McztTiltMeta::position(p->target.tilt(), p->speeds->tilt)),
        McztVocab::stopOf(), McztConfig::expectedDurationMs);
}
class SnapshotGimbal final : public GMBDevice<ProbeHandle, McztCollector>
{
    Q_OBJECT
public:
    SnapshotGimbal() : GMBDevice("SnapshotGimbal", {}, nullptr) {}
    bool withinTravel(double pan, double tilt) const override { return builder_.withinTravel(pan, tilt); }
    mutable QList<QByteArray> orders;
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
        static_assert(FinalDevice<SnapshotGimbal, decltype(&SnapshotGimbal::PreDestruction)>);
        GMBDevice::PreDestruction();
    }
    std::optional<PanTiltModel> decodeStream(const QByteArray &) override { return std::nullopt; }
    bool issueGoTo(const std::optional<GMBMoveParameters> &) override { return false; }
    bool issueStop() override { return false; }
    std::shared_ptr<McztCollector> makeMoveCollector(const GMBMoveParameters &parameters) const override
    {
        return mcztCollector(builder_, parameters);
    }
    mutable McztDevice builder_{nullptr};
public:
    // 协程发令前对每束预验一次：在此记录真实成帧，检验启动快照逐束一致。
    std::optional<GMBMoveParameters> paramsFor(const PanTiltModel &target, std::chrono::milliseconds hold,
        const std::optional<GMBMoveParameters::Speeds> &speeds) const override
    {
        if (const auto result = mcztCollector(builder_, {target, hold, speeds}))
        {
            orders.append(result->buildStart().front());
            holds.append(hold);
        }
        return builder_.paramsFor(target, hold, speeds);
    }
};

bool hasSpeedCodes(const QByteArray &packet, quint16 pan, quint16 tilt)
{
    const auto *bytes = reinterpret_cast<const quint8 *>(packet.constData());
    return packet.size() == McztVocab::DownSize
        && qFromBigEndian<quint16>(bytes + McztVocab::DownPanSpeedOff) == pan
        && qFromBigEndian<quint16>(bytes + McztVocab::DownTiltSpeedOff) == tilt;
}

void mcztParameterSnapshot()
{
    McztDevice gimbal{nullptr};
    require(gimbal.metaObject()->indexOfProperty("panSpeed") == -1
            && gimbal.metaObject()->indexOfProperty("tiltSpeed") == -1, "backend retained editable speeds");
    require(gimbal.withinTravel(0, -2) && gimbal.withinTravel(360, 92)
            && !gimbal.withinTravel(0, -2.01), "preview no longer checks pure angle bounds");
    const PanTiltModel target(10, 20);
    const std::chrono::milliseconds hold = std::chrono::seconds(2);
    require(!GMBMoveParameters::speedsFromQml({{"panSpeed", 1.0}})
            && !GMBMoveParameters::speedsFromQml({{"panSpeed", NAN}, {"tiltSpeed", 1.0}}),
            "partial/nonfinite speed request accepted");
    const auto noSpeed = GMBMoveParameters::speedsFromQml({});
    require(noSpeed && !*noSpeed && !gimbal.paramsFor(target, hold, *noSpeed), "Mczt silently supplied cached/default speed");
    GMBMoveParameters parameters{target, hold, **GMBMoveParameters::speedsFromQml({{"panSpeed", 12.34}, {"tiltSpeed", 1.26}})};
    const auto original = mcztCollector(gimbal, parameters);
    require(original && hasSpeedCodes(original->buildStart().front(), 123, 13), "speed quantization differs");
    parameters.speeds = GMBMoveParameters::Speeds{-100, 100};
    const auto changed = mcztCollector(gimbal, parameters);
    require(changed && hasSpeedCodes(changed->buildStart().front(), 1, 20), "speed bounds not applied before encoding");
    const auto retry = original->makeSelf();
    require(retry->buildStart() == original->buildStart() && hasSpeedCodes(retry->buildStart().front(), 123, 13),
            "retry rebuilt commands from later settings");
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
    require(gimbal.device().open(ProbeParams{receive}) && card.device().open(ProbeParams{cardReceive})
            && spinUntil([&] { return gimbal.device().isOpen() && card.device().isOpen(); }), "snapshot devices offline");
    int hold = 3;
    QVariantMap input{{"panSpeed", 12.3}, {"tiltSpeed", 1.2}};
    require(task.start(&gimbal, {&card}, QList<double>(task.beamCount(), 10.0), 20.0, 1, hold, false, {}, input), "snapshot task did not start");
    hold = 5;
    input["panSpeed"] = 31.0; input["tiltSpeed"] = 1.8;
    require(gimbal.orders.size() == task.beamCount()
            && std::ranges::all_of(gimbal.holds, [](auto value) { return value == std::chrono::seconds(3); })
            && std::ranges::all_of(gimbal.orders, [](const auto &p) { return hasSpeedCodes(p, 123, 12); }),
            "task did not forward a single launch snapshot to every collector");
    task.stop();
    gimbal.orders.clear(); gimbal.holds.clear();
    require(task.start(&gimbal, {&card}, QList<double>(task.beamCount(), 10.0), 20.0, 1, hold, false, {}, input)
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
    QObject::connect(&parser, &PcapHandle::logMessage, &parser, [&](const QString &s) { logs << s; });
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
    require(card && card->hostPort == 0 && card->devicePort == 65535
            && card->deviceMAC.toString() == "00-11-22-33-44-55"
            && card->readTimeout == std::chrono::milliseconds(100) && card->kernelBufferBytes == (4 << 20),
            "card connection parameter conversion changed");
    const auto gimbal = PcapForm::parseParameters(parser, 0, "192.168.6.10", 1000, "192.168.6.6", 2000,
                                               std::nullopt, std::chrono::milliseconds(20), 1 << 20);
    require(gimbal && gimbal->deviceMAC.isNull() && gimbal->readTimeout == std::chrono::milliseconds(20)
            && gimbal->kernelBufferBytes == (1 << 20), "gimbal ARP seed or read policy changed");
    require(logs.size() == 8, "successful conversion emitted an operation log");

    PcapSnapshotHandle handle;
    auto draft = *card;
    const auto original = draft;
    require(handle.open(draft) && spinUntil([&] { return handle.isOpen(); }), "snapshot connection failed");
    draft.hostPort = 12345;
    draft.deviceIPv4 = gimbal->deviceIPv4;
    require(handle.snapshot(0) == original && !handle.open(original), "draft edit or duplicate start changed live connection");
    handle.loseConnection();
    require(spinUntil([&] { return !handle.isOpen(); }), "did not enter reconnect gap");
    require(!handle.open(draft), "reconnect gap accepted a replacement seed");
    require(spinUntil([&] { return handle.opens() == 2 && handle.isOpen(); }), "automatic reconnect failed");
    require(handle.snapshot(1) == original, "automatic reconnect used edited draft");
    require(handle.open(draft) && spinUntil([&] { return handle.opens() == 3 && handle.isOpen(); }), "explicit changed connection failed");
    require(handle.snapshot(2) == draft, "explicit connection ignored current form");
    handle.close();
}

int main(int argc, char **argv)
{
#ifdef PROBE_MISSING_STREAM
    ProbeCore missingStream;
#endif
#ifdef PROBE_MISSING_DECODE
    MissingDecode missingDecode;
#endif
    QGuiApplication app(argc, argv);
    if (app.arguments().contains("--daq-ownership"))
    {
        workerOwnership();
        workerShutdown();
        workerConstructionFailure();
        sourceTypeChecks();
        acquisitionStartAndSaveSnapshot();
        queuedCompletionDestruction();
        oldCompletionWatchdog(true, false);
        staleAttemptDoesNotConsume();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: DAQ static factories, thread-local processor ownership, shutdown, consumption and cancellation");
        return 0;
    }
    if (app.arguments().contains("--awaiter-handoffs"))
    {
        awaiterHandoffs();
        reusedCollectorInputs();
        coroutineContracts();
        nullCollectorCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        return 0;
    }
    if (app.arguments().contains("--reused-collectors"))
    {
        reusedCollectorInputs();
        coroutineContracts();
        nullCollectorCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: existing cancellation, rejection and completed-frame consumption unchanged");
        return 0;
    }
    if (app.arguments().contains("--coro-contracts"))
    {
        coroutineContracts();
        nullCollectorCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: rejection cleanup and completed-frame retention unchanged");
        return 0;
    }
    if (app.arguments().contains("--null-collectors"))
    {
        nullCollectorCleanup();
        partialGroupCompletion(1);
        partialGroupCompletion(2);
        qInfo("PASS: completed frames retained after group failure and cancellation");
        return 0;
    }
    if (app.arguments().contains("--reject-foreign-stop") || app.arguments().contains("--reject-self-stop"))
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
        if (app.arguments().contains("--reject-foreign-stop"))
        {
            std::jthread other([&] { handle.close(); });
            other.join();
        }
        else
        {
            require(handle.open({std::make_shared<ProbeState>()}), "self-stop probe start failed");
            require(handle.wait(5000), "self-stop probe timed out");
        }
        qFatal("invalid stop unexpectedly returned");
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
    handleStopConstraints();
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
    workerShutdown();
    workerConstructionFailure();
    workerOwnership();
    liveDevices();
    retiringBorrowedDevice();
    queuedCompletionDestruction();
    acquisitionStartAndSaveSnapshot();
    sourceTypeChecks();
    nullCollectorCleanup();
    teardownSendFailures();
    for (const bool oldHasRun : {false, true})
        for (const bool replaceConnection : {false, true})
            synchronousConnectionCleanup(oldHasRun, replaceConnection);
    for (const bool timedNext : {false, true})
        reconnectBeforeQueuedStatus(timedNext);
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
    qInfo("PASS: concepts, pure hooks, concrete/base destruction, active callback/worker waits, cancellation, connecting/reconnect shutdown, QML log thread/queued poses, live devices, typed begin, onConsume, old completion watchdog, synchronous close/reopen, old status cannot cancel new task, partial failure/cancel/close retention");
}

#include "probe.moc"
