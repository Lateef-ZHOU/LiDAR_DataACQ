#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QDateTime>
#include <QDir>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include "UI/QmlTemplate.h"
#include "Device/Base/DeviceCoro.h"
#include "Device/DAQ/AcqSaver.h"
#include "Device/DAQ/DAQDevice.h"
#include "Device/GMB/GMBDevice.h"

// 任务族基：选择、保存、启停、日志和运行状态归这里；计划与协程由具体任务实现。
// QML 直接使用本对象，不另持页面控制器或第二个任务对象。
// 设备退出时同步收回协程并移出候选；任务末端析构首句 cancelRun()。
class TaskBase : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    Q_PROPERTY(int settle READ settle WRITE setSettle NOTIFY settleChanged)
    Q_PROPERTY(int settleMin READ settleMin CONSTANT)
    Q_PROPERTY(int settleMax READ settleMax CONSTANT)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin NOTIFY devicesChanged)
    Q_PROPERTY(int accumMax READ accumMax NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList gimbals READ gimbals NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList cards READ cards NOTIFY devicesChanged)
    Q_PROPERTY(QObject *gimbal READ gimbalObject NOTIFY devicesChanged)
    Q_PROPERTY(int beamCount READ beamCount CONSTANT)
    Q_PROPERTY(bool running READ running NOTIFY runChanged)
    Q_PROPERTY(QString phaseText READ phaseText NOTIFY runChanged)
    Q_PROPERTY(QString beamText READ beamText NOTIFY runChanged)
    Q_PROPERTY(QString deliveredText READ deliveredText NOTIFY runChanged)
    Q_PROPERTY(QString scopeText READ scopeText NOTIFY runChanged)
    Q_PROPERTY(QString sinceText READ sinceText NOTIFY runChanged)
    Q_PROPERTY(int currentBeam READ currentBeam NOTIFY runChanged)

public:
    using Cards = std::vector<std::reference_wrapper<DAQDeviceBase>>;
    explicit TaskBase(QObject *parent = nullptr) : QObject(parent) {}
    ~TaskBase() override = default;

    [[nodiscard]] virtual QString displayName() const = 0;
    [[nodiscard]] virtual QString subtitle() const = 0;
    // 官邸提供主区；族层统一提交右栏内容、顺序与计划接线。
    [[nodiscard]] virtual QmlTemplate viewTemplate() = 0;
    [[nodiscard]] virtual int beamCount() const noexcept = 0;

    // planRole 只描述 Task 内的计划接线：provider 交出唯一 plan，consumer 借用它。
    // 普通分区不带标记；不扩展通用 QmlTemplate，也不在 C++ 保存 QML 实例。
    [[nodiscard]] QVariantList sectionTemplates()
    {
        const QVariantMap properties{{"task", QVariant::fromValue(static_cast<QObject *>(this))}};
        const QmlTemplate selection{QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskSelectionSection.qml")), properties};
        const QmlTemplate save{QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskSaveSection.qml")), properties};
        const QmlTemplate run{QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskRunSection.qml")), properties};
        auto planSection = planTemplate().toVariantMap();
        planSection.insert(QStringLiteral("planRole"), QStringLiteral("provider"));
        auto runSection = run.toVariantMap();
        runSection.insert(QStringLiteral("planRole"), QStringLiteral("consumer"));
        return {selection.toVariantMap(), planSection, save.toVariantMap(), runSection};
    }

    // 仅由设备 QML 官邸登记其内部业务对象，预览只取得该官邸的公开接口。
    Q_INVOKABLE void addGimbal(QObject *object, QObject *facade)
    {
        if (auto *gmb = dynamic_cast<GMBDeviceBase *>(object)) addGimbal(*gmb, facade);
    }
    Q_INVOKABLE void addCard(QObject *object)
    {
        if (auto *card = dynamic_cast<DAQDeviceBase *>(object)) addCard(*card);
    }
    void addGimbal(GMBDeviceBase &gmb, QObject *facade = nullptr)
    {
        if (std::ranges::any_of(gimbals_, [&](const auto &row) { return &row.device.get() == &gmb; })) return;
        gimbals_.push_back({gmb, facade});
        connect(&gmb.device(), &DeviceBase::retiring, this, [this, &gmb] {
            cancelRun();
            const auto *selected = selectedGimbal();
            std::erase_if(gimbals_, [&](const auto &row) { return &row.device.get() == &gmb; });
            gimbalIndex_ = gimbals_.empty() ? -1 : 0;
            for (int i = 0; i < static_cast<int>(gimbals_.size()); ++i)
                if (&gimbals_[i].device.get() == selected) gimbalIndex_ = i;
            Q_EMIT devicesChanged();
            refreshRunState();
        });
        if (gimbalIndex_ < 0) gimbalIndex_ = 0;
        connect(&gmb.device(), &DeviceBase::statusChanged, this, &TaskBase::refreshRunState, Qt::QueuedConnection);
        Q_EMIT devicesChanged();
    }
    void addCard(DAQDeviceBase &card)
    {
        if (std::ranges::any_of(cards_, [&](const auto &row) { return &row.card.get() == &card; })) return;
        cards_.push_back({card, false});
        connect(&card.device(), &DeviceBase::retiring, this, [this, &card] {
            cancelRun();
            std::erase_if(cards_, [&](const auto &row) { return &row.card.get() == &card; });
            Q_EMIT devicesChanged();
            refreshRunState();
        });
        connect(&card.device(), &DeviceBase::statusChanged, this, &TaskBase::refreshRunState, Qt::QueuedConnection);
        Q_EMIT devicesChanged();
    }

    // 初次进度在急启动协程落槽前发出，装槽期间也算运行中。
    [[nodiscard]] bool running() const { return starting_ || (coro_ && !coro_->done()); }
    [[nodiscard]] QDateTime startedAt() const { return startedAt_; }

public Q_SLOTS:
    bool start(QList<double> worldAzimuths, const double worldElevation)
    {
        if (running()) { Q_EMIT logMessage(QStringLiteral("任务正在进行中")); return false; }
        auto *gmb = selectedGimbal();
        if (!gmb) { Q_EMIT logMessage(QStringLiteral("没有可选的云台")); return false; }
        Cards picked;
        QStringList scope{gmb->device().displayName() + QStringLiteral(" · ") + gmb->device().subtitle()};
        for (const auto &row : cards_)
            if (row.picked)
            {
                picked.push_back(row.card);
                const auto &device = row.card.get().device();
                scope << device.displayName() + QStringLiteral(" · ") + device.subtitle();
            }
        if (picked.empty()) { Q_EMIT logMessage(QStringLiteral("至少选一张采集卡")); return false; }
        if (worldAzimuths.size() != beamCount() || !std::isfinite(worldElevation)
            || !std::all_of(worldAzimuths.cbegin(), worldAzimuths.cend(), [](double az) { return std::isfinite(az); }))
        {
            Q_EMIT logMessage(QStringLiteral("世界角参数无效：束数不符或角度不是有限数"));
            return false;
        }
        std::vector<std::reference_wrapper<DeviceBase>> devices{gmb->device()};
        for (DAQDeviceBase &card : picked) devices.emplace_back(card.device());
        LockRequest request{displayName(), std::move(devices)};
        const std::optional<QDir> saveRoot = save_ ? std::optional{saveDir_} : std::nullopt;
        delivered_ = 0;
        scopeText_ = scope.join(QStringLiteral("；"));
        // DeviceCoro 不可移动，同类型 prvalue 直接构造；不能用 make_unique 转发。
        starting_ = true;
        coro_.reset(new DeviceCoro(run(std::move(request), *gmb, std::move(picked), std::move(worldAzimuths),
                                      worldElevation, accum_, std::chrono::seconds(settle_), saveRoot)));
        starting_ = false;
        const bool acquired = coro_->locked();
        refreshRunState();
        return acquired;
    }
    void stop()
    {
        if (!running()) { Q_EMIT logMessage(QStringLiteral("没有在跑的任务")); return; }
        cancelRun();
        Q_EMIT logMessage(QStringLiteral("任务已停止"));
        refreshRunState();
    }
    void pickGimbal(const int index)
    {
        if (index < 0 || index >= static_cast<int>(gimbals_.size()) || index == gimbalIndex_) return;
        gimbalIndex_ = index;
        Q_EMIT devicesChanged();
    }
    void setCardPicked(const int index, const bool picked)
    {
        if (index < 0 || index >= static_cast<int>(cards_.size()) || cards_[index].picked == picked) return;
        cards_[index].picked = picked;
        Q_EMIT devicesChanged();
    }

Q_SIGNALS:
    void logMessage(const QString &text) const;
    void devicesChanged();
    void saveChanged();
    void saveDirChanged();
    void settleChanged();
    void accumChanged();
    void runChanged();

protected:
    // 官邸只向任务族提供计划模板；任务 QML 入口通过 sectionTemplates 取得完整列表。
    [[nodiscard]] virtual QmlTemplate planTemplate() = 0;
    using GmbOrders = RunAwaiter<GMBDeviceBase>::Orders;
    virtual DeviceCoro run(LockRequest, GMBDeviceBase &, Cards, QList<double>, double, int,
                          std::chrono::milliseconds, std::optional<QDir>) = 0;

private:
    [[nodiscard]] GMBDeviceBase *selectedGimbal() const
    {
        return gimbalIndex_ < 0 ? nullptr : &gimbals_[gimbalIndex_].device.get();
    }
    [[nodiscard]] QObject *gimbalObject() const
    {
        return gimbalIndex_ < 0 ? nullptr : gimbals_[gimbalIndex_].facade.data();
    }

protected:
    // 不发业务状态通知，不调用虚函数；末端析构在自己的成员拆除前调用。
    void cancelRun() noexcept { coro_.reset(); }
    [[nodiscard]] QDateTime beginSession() { return startedAt_ = QDateTime::currentDateTime(); }
    void completeBeam() noexcept { ++delivered_; }
    [[nodiscard]] bool prepareAll(const Cards &cards, const int accumSec, const std::shared_ptr<const DeviceLock> &lock)
    {
        for (DAQDeviceBase &card : cards)
            if (!card.prepare(accumSec, lock))
            {
                Q_EMIT logMessage(QString("采集卡 %1 · %2 准备失败（参数未下发 / 设备未连接）")
                                      .arg(card.device().displayName(), card.device().subtitle()));
                return false;
            }
        return true;
    }
    // 只构造等待器，共用本帧的锁/取消入口；co_await 和失败出口在每个具体协程内。
    [[nodiscard]] RunAwaiter<GMBDeviceBase> moveTo(const std::shared_ptr<DeviceLock> &lock,
        GMBDeviceBase &gmb, const std::shared_ptr<const GMBCollector> &collector, const int beam)
    {
        const auto target = collector->target();
        step(beam, Phase::Moving,
             QString("云台 前往 (水平 %1°, 俯仰 %2°)...").arg(target.pan(), 0, 'f', 2).arg(target.tilt(), 0, 'f', 2));
        return RunAwaiter<GMBDeviceBase>{lock, gmb, collector};
    }
    [[nodiscard]] RunAwaiter<DAQDeviceBase> acquireAt(const std::shared_ptr<DeviceLock> &lock,
        GMBDeviceBase &gmb, const Cards &cards, const GmbOrders &moved, const int beam, const int accumSec,
        const std::optional<QDir> &saveRoot, const QDateTime &sessionTime, const bool sync)
    {
        step(beam, Phase::Acquiring, QString("%1 张卡同时采集%2...").arg(static_cast<int>(cards.size()))
             .arg(saveRoot ? QStringLiteral("（落盘）") : QStringLiteral("（不落盘）")));
        const auto measured = moved[0].collector->measured();
        const auto world = measured ? std::optional{gmb.worldOf(*measured)} : std::nullopt;
        RunAwaiter<DAQDeviceBase>::Orders orders;
        for (DAQDeviceBase &card : cards)
            orders.push_back({card, card.collectorFor(accumSec, {world, saveRoot,
                AcqSaver::sessionDir(sessionTime, card.device().objectName()), sync})});
        return RunAwaiter<DAQDeviceBase>{lock, std::move(orders)};
    }

private:
    enum class Phase { Idle, Moving, Acquiring };
    void step(const int beam, const Phase phase, const QString &message)
    {
        beam_ = beam;
        phase_ = phase;
        Q_EMIT logMessage(message);
        Q_EMIT runChanged();
    }
    // 放锁是协程结束的必经点。排队后再读 done，避免 final_suspend 中途误判仍运行。
    void refreshRunState()
    {
        if (!running()) { beam_ = -1; phase_ = Phase::Idle; delivered_ = 0; }
        Q_EMIT runChanged();
    }
    [[nodiscard]] QVariantList gimbals() const
    {
        QVariantList list;
        for (int i = 0; i < static_cast<int>(gimbals_.size()); ++i)
        {
            const auto &device = gimbals_[i].device.get().device();
            list << QVariantMap{{"name", device.displayName()}, {"subtitle", device.subtitle()}, {"picked", i == gimbalIndex_}};
        }
        return list;
    }
    [[nodiscard]] QVariantList cards() const
    {
        QVariantList list;
        for (const auto &row : cards_)
        {
            const auto &device = row.card.get().device();
            list << QVariantMap{{"name", device.displayName()}, {"subtitle", device.subtitle()}, {"picked", row.picked}};
        }
        return list;
    }
    [[nodiscard]] bool save() const { return save_; }
    void setSave(const bool value)
    {
        if (save_ == value) return;
        save_ = value;
        Q_EMIT saveChanged();
        Q_EMIT logMessage(QStringLiteral("保存数据到本地：") + (value ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
    }
    [[nodiscard]] QUrl saveDirUrl() const { return QUrl::fromLocalFile(saveDir_.absolutePath()); }
    [[nodiscard]] QString saveDirText() const { return QDir::toNativeSeparators(saveDir_.absolutePath()); }
    void setSaveDir(const QUrl &folder)
    {
        if (!folder.isLocalFile()) { Q_EMIT logMessage(QStringLiteral("选中的不是本机目录，保存目录未改")); return; }
        const QDir dir(folder.toLocalFile());
        if (dir == saveDir_) return;
        saveDir_ = dir;
        Q_EMIT saveDirChanged();
    }
    [[nodiscard]] int settle() const { return settle_; }
    [[nodiscard]] static int settleMin() { return 2; }
    [[nodiscard]] static int settleMax() { return 600; }
    void setSettle(int value)
    {
        value = std::clamp(value, settleMin(), settleMax());
        if (value == settle_) return;
        settle_ = value;
        Q_EMIT settleChanged();
        Q_EMIT logMessage(QStringLiteral("停稳等待：%1 s").arg(value));
    }
    [[nodiscard]] int accum() const { return accum_; }
    [[nodiscard]] int accumMin() const
    {
        int value = std::numeric_limits<int>::min();
        for (const auto &row : cards_) value = std::max(value, row.card.get().accumMin());
        return value;
    }
    [[nodiscard]] int accumMax() const
    {
        int value = std::numeric_limits<int>::max();
        for (const auto &row : cards_) value = std::min(value, row.card.get().accumMax());
        return value;
    }
    void setAccum(int value)
    {
        value = std::clamp(value, accumMin(), accumMax());
        if (value == accum_) return;
        accum_ = value;
        Q_EMIT accumChanged();
        Q_EMIT logMessage(QStringLiteral("累积时间：%1 s").arg(value));
    }
    [[nodiscard]] QString phaseText() const
    {
        if (!running()) return QStringLiteral("空闲");
        switch (phase_)
        {
        case Phase::Moving: return QStringLiteral("云台前往");
        case Phase::Acquiring: return QStringLiteral("采集中");
        case Phase::Idle: return QStringLiteral("准备中");
        }
        return {};
    }
    [[nodiscard]] QString beamText() const
    {
        return running() && beam_ >= 0 && beamCount() > 1
            ? QStringLiteral("第 %1/%2 束").arg(beam_ + 1).arg(beamCount()) : QString();
    }
    [[nodiscard]] QString deliveredText() const
    {
        return delivered_ > 0 ? QStringLiteral("%1 次").arg(delivered_) : QStringLiteral("—");
    }
    [[nodiscard]] QString scopeText() const { return running() ? scopeText_ : QStringLiteral("—"); }
    [[nodiscard]] QString sinceText() const
    {
        return running() ? startedAt_.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QStringLiteral("—");
    }
    [[nodiscard]] int currentBeam() const { return running() ? beam_ : -1; }

    struct CardRow { std::reference_wrapper<DAQDeviceBase> card; bool picked; };
    struct GimbalRow { std::reference_wrapper<GMBDeviceBase> device; QPointer<QObject> facade; };
    std::vector<GimbalRow> gimbals_;
    std::vector<CardRow> cards_;
    int gimbalIndex_ = -1;
    QDir saveDir_ = QDir::current();
    bool save_ = false;
    int settle_ = 2, accum_ = 10;
    int beam_ = -1, delivered_ = 0;
    Phase phase_ = Phase::Idle;
    QString scopeText_;
    QDateTime startedAt_;
    bool starting_ = false; // 急启动落槽期间，不是关停状态。
    std::unique_ptr<DeviceCoro> coro_; // 最先析构，覆盖基类自身状态的寿命。
};
