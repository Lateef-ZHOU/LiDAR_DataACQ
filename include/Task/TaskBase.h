#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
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

// 任务族基只管理设备登记、启动校验、协程及运行状态。
// 可编辑设置由 QML 官邸持有，启动时一次传入；运行期间不回读界面。
// 设备退出时同步收回协程并移出候选；任务末端析构首句 cancelRun()。
class TaskBase : public QObject
{
    Q_OBJECT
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
        const QmlTemplate selection{QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskSelectionSection.qml")), {}};
        const QmlTemplate save{QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskSaveSection.qml")), {}};
        const QmlTemplate run{QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskRunSection.qml")), {}};
        auto planSection = planTemplate().toVariantMap();
        planSection.insert(QStringLiteral("planRole"), QStringLiteral("provider"));
        auto runSection = run.toVariantMap();
        runSection.insert(QStringLiteral("planRole"), QStringLiteral("consumer"));
        return {selection.toVariantMap(), planSection, save.toVariantMap(), runSection};
    }

    // 创建参数只交默认值与边界，不保存表单的当前值。
    [[nodiscard]] static QVariantMap settingsParameters()
    {
        return {{"settleMin", kSettleMin}, {"settleMax", kSettleMax}, {"settleDefault", kSettleMin},
                {"accumDefault", 10}, {"saveDirDefault", QUrl::fromLocalFile(QDir::currentPath())}};
    }

    // 仅设备官邸登记内部对象；启动按官邸身份解析，不使用界面列表下标。
    Q_INVOKABLE bool addGimbal(QObject *object, QObject *facade)
    {
        auto *gmb = dynamic_cast<GMBDeviceBase *>(object);
        return gmb && addGimbal(*gmb, facade);
    }
    Q_INVOKABLE bool addCard(QObject *object, QObject *facade)
    {
        auto *card = dynamic_cast<DAQDeviceBase *>(object);
        return card && addCard(*card, facade);
    }
    bool addGimbal(GMBDeviceBase &gmb, QObject *facade)
    {
        if (!facade || std::ranges::any_of(gimbals_, [&](const auto &row) {
            return &row.device.get() == &gmb || row.facade == facade;
        })) return false;
        gimbals_.push_back({gmb, facade});
        connect(&gmb.device(), &DeviceBase::retiring, this, [this, &gmb, facade = QPointer<QObject>(facade)] {
            cancelRun();
            std::erase_if(gimbals_, [&](const auto &row) { return &row.device.get() == &gmb; });
            Q_EMIT deviceRemoved(facade.data());
            refreshRunState();
        });
        connect(&gmb.device(), &DeviceBase::statusChanged, this, &TaskBase::refreshRunState, Qt::QueuedConnection);
        return true;
    }
    bool addCard(DAQDeviceBase &card, QObject *facade)
    {
        if (!facade || std::ranges::any_of(cards_, [&](const auto &row) {
            return &row.card.get() == &card || row.facade == facade;
        })) return false;
        cards_.push_back({card, facade});
        connect(&card.device(), &DeviceBase::retiring, this, [this, &card, facade = QPointer<QObject>(facade)] {
            cancelRun();
            std::erase_if(cards_, [&](const auto &row) { return &row.card.get() == &card; });
            Q_EMIT deviceRemoved(facade.data());
            refreshRunState();
        });
        connect(&card.device(), &DeviceBase::statusChanged, this, &TaskBase::refreshRunState, Qt::QueuedConnection);
        return true;
    }

    // 初次进度在急启动协程落槽前发出，装槽期间也算运行中。
    [[nodiscard]] bool running() const { return starting_ || (coro_ && !coro_->done()); }
    [[nodiscard]] QDateTime startedAt() const { return startedAt_; }

public Q_SLOTS:
    bool start(QObject *gimbal, const QList<QObject *> &cards, QList<double> worldAzimuths,
               const double worldElevation, const int accumSec, const int settleSec,
               const bool save, const QUrl &folder, const QVariantMap &movement)
    {
        if (running()) { Q_EMIT logMessage(QStringLiteral("任务正在进行中")); return false; }
        const auto gimbalRow = std::ranges::find_if(gimbals_, [gimbal](const auto &row) {
            return gimbal && row.facade == gimbal;
        });
        if (gimbalRow == gimbals_.end()) {
            Q_EMIT logMessage(QStringLiteral("没有可用的已登记云台")); return false;
        }
        auto *gmb = &gimbalRow->device.get();
        const auto parameters = GMBMoveParameters::fromQml(movement);
        if (!parameters) { Q_EMIT logMessage(QStringLiteral("云台运动参数无效，任务未启动")); return false; }
        Cards picked;
        QStringList scope{gmb->device().displayName() + QStringLiteral(" · ") + gmb->device().subtitle()};
        for (auto *card : cards)
        {
            const auto row = std::ranges::find_if(cards_, [card](const auto &entry) {
                return card && entry.facade == card;
            });
            if (row == cards_.end() || std::ranges::any_of(picked, [&](const auto &entry) {
                return &entry.get() == &row->card.get();
            })) {
                Q_EMIT logMessage(QStringLiteral("采集卡未登记或重复选择，任务未启动")); return false;
            }
            picked.push_back(row->card);
            const auto &device = row->card.get().device();
            scope << device.displayName() + QStringLiteral(" · ") + device.subtitle();
        }
        if (picked.empty()) { Q_EMIT logMessage(QStringLiteral("至少选一张采集卡")); return false; }
        if (settleSec < kSettleMin || settleSec > kSettleMax) {
            Q_EMIT logMessage(QStringLiteral("停稳等待超出范围，任务未启动")); return false;
        }
        std::optional<QDir> saveRoot;
        if (save) {
            if (!folder.isValid() || !folder.isLocalFile() || folder.toLocalFile().isEmpty()) {
                Q_EMIT logMessage(QStringLiteral("保存目录不是有效的本机目录，任务未启动")); return false;
            }
            saveRoot.emplace(folder.toLocalFile());
        }
        if (worldAzimuths.size() != beamCount() || !std::isfinite(worldElevation)
            || !std::all_of(worldAzimuths.cbegin(), worldAzimuths.cend(), [](double az) { return std::isfinite(az); }))
        {
            Q_EMIT logMessage(QStringLiteral("世界角参数无效：束数不符或角度不是有限数"));
            return false;
        }
        std::vector<std::reference_wrapper<DeviceBase>> devices{gmb->device()};
        for (DAQDeviceBase &card : picked) devices.emplace_back(card.device());
        LockRequest request{displayName(), std::move(devices)};
        delivered_ = 0;
        scopeText_ = scope.join(QStringLiteral("；"));
        // DeviceCoro 不可移动，同类型 prvalue 直接构造；不能用 make_unique 转发。
        starting_ = true;
        coro_.reset(new DeviceCoro(run(std::move(request), *gmb, std::move(picked), std::move(worldAzimuths),
                                      worldElevation, accumSec, std::chrono::seconds(settleSec), std::move(saveRoot), *parameters)));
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

Q_SIGNALS:
    void logMessage(const QString &text) const;
    void deviceRemoved(QObject *facade);
    void runChanged();

protected:
    // 官邸只向任务族提供计划模板；任务 QML 入口通过 sectionTemplates 取得完整列表。
    [[nodiscard]] virtual QmlTemplate planTemplate() = 0;
    using GmbOrders = RunAwaiter<GMBDeviceBase>::Orders;
    virtual DeviceCoro run(LockRequest, GMBDeviceBase &, Cards, QList<double>, double, int,
                          std::chrono::milliseconds, std::optional<QDir>, GMBMoveParameters) = 0;

    // 不发业务状态通知，不调用虚函数；末端析构在自己的成员拆除前调用。
    void cancelRun() noexcept { coro_.reset(); }
    [[nodiscard]] QDateTime beginSession() { return startedAt_ = QDateTime::currentDateTime(); }
    void completeBeam() noexcept { ++delivered_; }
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

    static constexpr int kSettleMin = 2, kSettleMax = 600;
    struct CardRow { std::reference_wrapper<DAQDeviceBase> card; QPointer<QObject> facade; };
    struct GimbalRow { std::reference_wrapper<GMBDeviceBase> device; QPointer<QObject> facade; };
    std::vector<GimbalRow> gimbals_;
    std::vector<CardRow> cards_;
    int beam_ = -1, delivered_ = 0;
    Phase phase_ = Phase::Idle;
    QString scopeText_;
    QDateTime startedAt_;
    bool starting_ = false; // 急启动落槽期间，不是关停状态。
    std::unique_ptr<DeviceCoro> coro_; // 最先析构，覆盖基类自身状态的寿命。
};
