#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSemaphore>
#include <QThread>
#include <QQmlEngine>
#include <QQmlComponent>
#include "Device/DeviceHub.h"
#include "Workbench/TaskPage.h"

// 用确定性屏障卡住回调，避免靠睡眠碰运气重现退出竞态。
void require(bool ok, const char *message)
{
    if (!ok) qFatal("%s", message);
}

void acquire(QSemaphore &semaphore)
{
    require(semaphore.tryAcquire(1, 5000), "barrier timed out");
}

struct ProbeState
{
    QSemaphore opening, allowOpen, entered, allowCallback, breaking, allowLoop, loopExited;
    std::atomic<int> active = 0, callbacks = 0, cleanups = 0, membersDestroyed = 0;
    bool delayOpen = false;
    bool reconnect = false;
};

struct ProbeParams
{
    std::shared_ptr<ProbeState> state;
    bool operator==(const ProbeParams &) const = default;
};

struct ProbeConn { std::shared_ptr<ProbeState> state; };

class ProbeHandle final : public Handle<ProbeParams, ProbeConn>
{
    Q_OBJECT
public:
    using Handle::Handle;
    ~ProbeHandle() override { stop(); }
Q_SIGNALS:
    void connectionChanged(bool) override;
    void logMessage(const QString &text) const final;
private:
    std::shared_ptr<ProbeConn> connOpen(const ProbeParams &params) override
    {
        opening_.store(params.state);
        params.state->opening.release();
        if (params.state->delayOpen) acquire(params.state->allowOpen);
        return std::make_shared<ProbeConn>(params.state);
    }
    bool connLoop(std::shared_ptr<ProbeConn> conn, Sink sink) override
    {
        const auto state = conn->state;
        sink(conn, QByteArray("frame"), {});
        if (state->reconnect)
        {
            state->loopExited.release();
            return false;
        }
        acquire(state->allowLoop);
        return true;
    }
    void connBreak(std::shared_ptr<ProbeConn>) const final
    {
        if (auto state = opening_.load())
        {
            state->breaking.release();
            state->allowLoop.release();
        }
    }
    bool connSend(std::shared_ptr<ProbeConn>, const QByteArray &) const override { return true; }
    RXRuling onRX(const QByteArray &raw, RxTime at, std::shared_ptr<ProbeConn>) override
    {
        return {RXRuling::Decode, raw, at};
    }
    TXRuling onTX(const QByteArray &raw, std::shared_ptr<ProbeConn>) const override
    {
        return {TXRuling::Encode, raw};
    }
    std::atomic<std::shared_ptr<ProbeState>> opening_;
};

class ProbeCollector final : public Collector<QByteArray>
{
public:
    std::shared_ptr<ProbeCollector> makeSelf() const { return std::make_shared<ProbeCollector>(); }
    bool settled() const override { return false; }
    QList<QByteArray> buildStart() const override { return {}; }
    int timeoutMs() const override { return 0; }
private:
    void onFeed(const QByteArray &, RxTime) override {}
};

// 只欠 onStream；没有默认空体时不能构造。
class MissingStream : public Device<ProbeHandle, ProbeCollector>
{
public:
    QList<QUrl> sectionUrls() override { return {}; }
    QUrl chartsQml() override { return {}; }
    QString displayName() const override { return {}; }
    QString subtitle() const override { return {}; }
};
static_assert(std::is_abstract_v<MissingStream>);
static_assert(!DeviceLifecycleLayer<MissingStream>); // 继承父层实现不算本层声明。

class ProbeDevice final : public MissingStream
{
public:
    explicit ProbeDevice(std::shared_ptr<ProbeState> state) : state_(std::move(state)), sentinel_{state_} {}
    ~ProbeDevice() override { PreDestruction(); }
    void PreDestruction() noexcept final
    {
        if (!stopForDestruction()) return;
        require(state_->active == 0, "cleanup overlapped receive callback");
        ++state_->cleanups;
        MissingStream::PreDestruction();
    }
private:
    std::optional<QByteArray> onStream(const QByteArray &raw, const RxTime) override
    {
        ++state_->active;
        ++state_->callbacks;
        Q_EMIT logSource().logMessage(QStringLiteral("probe stream message"));
        state_->entered.release();
        acquire(state_->allowCallback);
        require(state_->cleanups == 0 && state_->membersDestroyed == 0, "callback saw destroyed state");
        --state_->active;
        return raw;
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
};
static_assert(FinalDevice<ProbeDevice>);

class MissingDecode : public GMBDevice<ProbeHandle>
{
public:
    using GMBDevice::GMBDevice;
    QString displayName() const override { return {}; }
    QString subtitle() const override { return {}; }
    bool hasSlipRing() const noexcept override { return true; }
private:
    std::shared_ptr<GMBCollector> makeMoveCollector(const PanTiltModel &, std::chrono::milliseconds) const override { return {}; }
    void issueGoTo(const PanTiltModel &, const QString &) override {}
    void issueStop() override {}
    QUrl connectionQml() const override { return {}; }
    QUrl controlQml() const override { return {}; }
    void anglesReady(double, double, double, double, double) override {}
};
static_assert(std::is_abstract_v<MissingDecode>);

class WithDecode final : public MissingDecode
{
public:
    using MissingDecode::MissingDecode;
    ~WithDecode() override { PreDestruction(); }
    void PreDestruction() noexcept final
    {
        if (!stopForDestruction()) return;
        MissingDecode::PreDestruction();
    }
private:
    std::optional<PanTiltModel> decodeStream(const QByteArray &) override { return {}; }
};
static_assert(FinalDevice<WithDecode>); // 加上 decodeStream 即完整，排除其他纯虚造成的假阳性。

class NonFinal : public MissingStream
{
public:
    void PreDestruction() noexcept override {}
};
static_assert(DeviceLifecycleLayer<NonFinal> && !FinalDevice<NonFinal>);

struct WorkerState
{
    QSemaphore entered, finish;
    std::atomic<int> active = 0, cleanups = 0, processed = 0;
};

class BlockingWorker final : public DAQWorker<SimCardCollector>
{
public:
    explicit BlockingWorker(std::shared_ptr<WorkerState> state) : state_(std::move(state)) {}
    void operator()(const std::shared_ptr<const SimCardCollector> &, const std::optional<WorldModel> &,
                    const std::optional<QDir> &, const QString &, bool) override
    {
        ++state_->active;
        state_->entered.release();
        acquire(state_->finish);
        require(state_->cleanups == 0, "DAQ state cleaned before worker finished");
        ++state_->processed;
        --state_->active;
    }
private:
    const std::shared_ptr<WorkerState> state_;
};

class BlockingDAQ final : public DAQDevice<ProbeHandle, SimCardCollector>
{
public:
    explicit BlockingDAQ(std::shared_ptr<WorkerState> state)
        : DAQDevice(nullptr, std::make_shared<BlockingWorker>(state), 1), state_(std::move(state)) {}
    ~BlockingDAQ() override { PreDestruction(); }
    void PreDestruction() noexcept final
    {
        if (!stopForDestruction()) return;
        require(state_->active == 0, "DAQ cleanup overlapped worker");
        ++state_->cleanups;
        DAQDevice::PreDestruction();
    }
    bool prepare(int, const std::shared_ptr<const DeviceLock> &) override { return true; }
    int accumMin() const noexcept override { return 1; }
    int accumMax() const noexcept override { return 1; }
    QUrl chartsQml() override { return {}; }
    QString displayName() const override { return {}; }
    QString subtitle() const override { return {}; }
private:
    std::shared_ptr<SimCardCollector> makeAcqCollector(int accumSec) override { return std::make_shared<SimCardCollector>(accumSec); }
    QUrl connectionQml() const override { return {}; }
    QUrl controlQml() const override { return {}; }
    const std::shared_ptr<WorkerState> state_;
};
static_assert(FinalDevice<BlockingDAQ>);

void callbackShutdown(bool throughDestructor)
{
    auto state = std::make_shared<ProbeState>();
    auto device = std::make_unique<ProbeDevice>(state);
    require(device->open({state}), "open failed");
    acquire(state->entered);
    int canceled = 0, unlocked = 0;
    auto lock = std::make_shared<DeviceLock>();
    lock->arm([&] { ++unlocked; });
    require(device->tryLock(lock, "probe"), "lock failed");
    require(device->start(std::make_shared<ProbeCollector>(), [&](auto result) {
        require(!result && state->active == 0, "run cancellation preceded callback exit");
        ++canceled;
    }, lock), "run start failed");
    std::jthread release([state] {
        acquire(state->breaking);
        require(state->active == 1 && state->cleanups == 0, "shutdown did not wait for callback");
        state->allowCallback.release();
    });
    if (throughDestructor) device.reset();
    else
    {
        DeviceBase &base = *device;
        base.PreDestruction(); // 经族基进入末端实现。
        base.PreDestruction();
        require(!device->isOpen(), "connection survived shutdown");
        require(!device->open({state}), "closed device restarted");
        device.reset();
    }
    release.join();
    QCoreApplication::processEvents();
    require(canceled == 1 && unlocked == 1 && state->cleanups == 1 && state->membersDestroyed == 1,
            "shutdown was not exactly once");
}

void connectingShutdown()
{
    auto state = std::make_shared<ProbeState>();
    state->delayOpen = true;
    ProbeDevice device(state);
    require(device.open({state}), "open failed");
    acquire(state->opening);
    std::jthread release([state] {
        acquire(state->breaking);
        state->allowOpen.release();
    });
    device.PreDestruction();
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
    TaskPage task;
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
        {"source", QVariant::fromValue(device.logSourceObject())},
        {"audit", QVariant::fromValue(static_cast<QObject *>(&audit))}}));
    require(panel != nullptr, "QML log thread probe failed to instantiate");
    require(device.logSourceObject()->thread() == QCoreApplication::instance()->thread(), "Handle source has wrong affinity");
    state->allowCallback.release();
    require(device.open({state}), "log probe open failed");
    acquire(state->entered);
    require(audit.messages.isEmpty(), "worker log executed QML without GUI event delivery");
    require(spinUntil([&] { return audit.messages.size() == 2; }), "QML logs missing or duplicated");
    require(audit.messages[0] == QStringLiteral("设备连接成功") && audit.messages[1] == QStringLiteral("probe stream message"),
            "Handle and stream log ordering changed");
    device.PreDestruction();
    require(spinUntil([&] { return audit.messages.size() == 3; }), "QML shutdown log missing");
    require(audit.messages.back() == QStringLiteral("设备连接断开"), "wrong shutdown log");

    // 同一 QML 处理器直接监听 AcqTask，任务设置与操作不经 TaskPage 信号中转。
    audit.messages.clear();
    require(panel->setProperty("source", QVariant::fromValue(task.logSourceObject())), "cannot bind AcqTask source");
    task.setProperty("save", true);
    task.stop();
    require(audit.messages == QStringList{QStringLiteral("保存数据到本地：已勾选"), QStringLiteral("没有在跑的任务")},
            "task settings or operation log missing or duplicated");
    auto *source = qobject_cast<AcqTask *>(task.logSourceObject());
    require(source != nullptr, "task log source is not AcqTask");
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
    ProbeDevice device(state);
    state->allowCallback.release();
    require(device.open({state}), "open failed");
    acquire(state->loopExited);
    require(spinUntil([&] { return !device.isOpen(); }), "connection did not enter reconnect gap");
    device.PreDestruction();
    require(state->callbacks == 1, "reconnected after shutdown");
}

void repeatedConnect()
{
    SimGimbalDevice gimbal;
    int angles = 0;
    QObject::connect(&gimbal, &SimGimbalDevice::anglesReady, &gimbal, [&](double, double, double, double, double) { ++angles; });
    for (int i = 0; i < 5; ++i)
    {
        const int before = angles;
        gimbal.onConnect();
        require(spinUntil([&] { return angles > before; }), "reopened gimbal produced no data");
        gimbal.onDisconnect();
        require(!gimbal.isOpen(), "ordinary close failed");
        QCoreApplication::processEvents();
    }
    gimbal.onConnect();
    require(spinUntil([&] { return gimbal.isOpen(); }), "final reopen failed");
    QThread::msleep(30); // 故意积压主线程角度投递。
    gimbal.PreDestruction();
    const int before = angles;
    QCoreApplication::processEvents();
    require(angles == before, "queued pose published after shutdown");
}

void workerShutdown()
{
    auto receive = std::make_shared<ProbeState>();
    auto worker = std::make_shared<WorkerState>();
    BlockingDAQ device(worker);
    require(device.open({receive}), "DAQ open failed");
    require(spinUntil([&] { return device.isOpen(); }), "DAQ connection failed");
    auto frame = std::make_shared<SimCardCollector>(1);
    require(frame->feed(QByteArray(SimCardConfig::frameBytes, '\0'), {}), "test frame invalid");
    device.consume({}, frame, {}, {}, {}, false);
    acquire(worker->entered);
    std::jthread release([&] {
        acquire(receive->breaking);
        while (device.isOpen()) QThread::msleep(1);
        require(worker->active == 1 && worker->cleanups == 0, "worker wait skipped");
        worker->finish.release();
    });
    device.PreDestruction();
    release.join();
    device.consume({}, frame, {}, {}, {}, false); // 已关停，不再排入 worker。
    device.PreDestruction();
    require(worker->active == 0 && worker->cleanups == 1 && worker->processed == 1, "worker shutdown failed");
}

void liveDevices()
{
    for (int repeat = 0; repeat < 3; ++repeat)
    {
        int frames = 0;
        DeviceHub hub;
        auto &gimbal = dynamic_cast<SimGimbalDevice &>(hub.gimbals().back().get().device());
        auto &card = dynamic_cast<SimCardDevice &>(hub.cards().back().get().device());
        QObject::connect(&card, &SimCardDevice::specReady, &card, [&](const QVector<double> &values) {
            require(values.size() == SimCardConfig::geometry.row * SimCardConfig::geometry.col, "invalid live spectrum");
            ++frames;
        });
        gimbal.onConnect();
        require(spinUntil([&] { return gimbal.currentWorld().has_value(); }), "no virtual gimbal data");
        card.onConnect();
        require(spinUntil([&] { return card.isOpen(); }), "virtual card did not connect");
        card.setAccum(1);
        card.startTest();
        require(card.isLocked(), "test acquisition did not start");
        require(spinUntil([&] { return frames > 0; }), "no processed spectrum from live DAQ");
        // Hub 在成员仍完整时关停，覆盖实际采集协程、worker 与云台跨设备读口。
    }
    QCoreApplication::processEvents();
}

int main(int argc, char **argv)
{
#ifdef PROBE_MISSING_STREAM
    MissingStream missingStream;
#endif
#ifdef PROBE_MISSING_DECODE
    MissingDecode missingDecode(0, 360, 0, 90, std::chrono::seconds(1), std::chrono::milliseconds(10));
#endif
    QCoreApplication app(argc, argv);
    for (int i = 0; i < 12; ++i)
    {
        callbackShutdown(false);
        callbackShutdown(true);
        connectingShutdown();
        reconnectShutdown();
    }
    qmlThreadLogging();
    repeatedConnect();
    workerShutdown();
    liveDevices();
    qInfo("PASS: concepts, pure hooks, active callback/worker waits, cancellation, idempotence, connecting/reconnect shutdown, QML log thread/queued poses, live devices");
}

#include "probe.moc"
