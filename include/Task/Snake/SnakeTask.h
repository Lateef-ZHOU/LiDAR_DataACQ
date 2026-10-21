#pragma once
#include "Task/TaskBase.h"
#include "Task/BeamCompassItem.h"
#include "Algorithm/Wind/WindProfile.h"

// 蛇形四轴：页面持世界角输入，协程生成 Collector 并直接表达编排。
class SnakeTask final : public TaskBase
{
    Q_OBJECT
public:
    explicit SnakeTask(QObject *parent = nullptr) : TaskBase(parent) {}
    ~SnakeTask() override { cancelRun(); }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("蛇形四轴"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("往返循环"); }
    [[nodiscard]] int beamCount() const noexcept override { return WindProfile::kBeams; }
    [[nodiscard]] QmlTemplate viewTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskPlanView.qml")),
                {{"task", QVariant::fromValue(static_cast<QObject *>(this))},
                 {"pathStyle", static_cast<int>(BeamCompassItem::Snake)}}};
    }
private:
    [[nodiscard]] QmlTemplate planTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SnakeTaskPlan.qml")),
                {{"task", QVariant::fromValue(static_cast<QObject *>(this))}}};
    }
    DeviceCoro run(LockRequest, GMBDeviceBase &gmb, Cards cards, QList<double> worldAzimuths,
                   double worldElevation, int accumSec, std::chrono::milliseconds hold,
                   std::optional<QDir> saveRoot) override
    {
        const auto lock = co_await HeldLock{};
        if (!lock)
        {
            Q_EMIT logMessage("设备被占用或未连接，任务未启动");
            co_return;
        }
        // 全部世界目标先验行程，再发任何任务指令；Collector 同时承载请求和到位结果。
        QList<std::shared_ptr<const GMBCollector>> targets;
        for (const double azimuth : worldAzimuths)
        {
            auto collector = gmb.collectorFor(gmb.gimbalOf(WorldModel(azimuth, worldElevation)), hold);
            if (!collector)
            {
                Q_EMIT logMessage("有束超出云台行程，任务未启动");
                co_return;
            }
            targets.push_back(std::move(collector));
        }
        if (!prepareAll(cards, accumSec, lock))
            co_return;
        QDateTime sessionTime = beginSession();
        {
            const auto moved = co_await moveTo(lock, gmb, targets[0], 0);
            if (moved.empty())
            {
                Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
                co_return;
            }
            const auto framed = co_await acquireAt(lock, gmb, cards, moved, 0, accumSec, saveRoot, sessionTime, false);
            if (framed.empty())
            {
                Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                co_return;
            }
            completeBeam();
        }
        constexpr int last = WindProfile::kBeams - 1;
        for (;;)
        {
            for (int beam = 1; beam <= last; ++beam)
            {
                const auto moved = co_await moveTo(lock, gmb, targets[beam], beam);
                if (moved.empty())
                {
                    Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                const auto framed = co_await acquireAt(lock, gmb, cards, moved, beam, accumSec, saveRoot, sessionTime, beam == last);
                if (framed.empty())
                {
                    Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                completeBeam();
            }
            sessionTime = QDateTime::currentDateTime();

            for (int beam = last - 1; beam >= 0; --beam)
            {
                const auto moved = co_await moveTo(lock, gmb, targets[beam], beam);
                if (moved.empty())
                {
                    Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                const auto framed = co_await acquireAt(lock, gmb, cards, moved, beam, accumSec, saveRoot, sessionTime, beam == 0);
                if (framed.empty())
                {
                    Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                completeBeam();
            }
            sessionTime = QDateTime::currentDateTime();
        }
    }
};
