#pragma once
#include "Task/TaskBase.h"
#include "Task/BeamPlan.h"
#include "Algorithm/Wind/WindProfile.h"

// 蛇形四轴：本类持有波束参数、提供页面内容，并以唯一协程直接表达编排。
class SnakeTask final : public TaskBase
{
    Q_OBJECT
    Q_PROPERTY(double elevation READ elevation WRITE setElevation NOTIFY planChanged)
    Q_PROPERTY(QVariantList azimuths READ azimuths NOTIFY planChanged)
    Q_PROPERTY(QVariantMap preview READ preview NOTIFY planChanged)
public:
    explicit SnakeTask(QObject *parent = nullptr) : TaskBase(parent) { refreshPlan(); }
    ~SnakeTask() override { cancelRun(); }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("蛇形四轴"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("往返循环"); }
    [[nodiscard]] int beamCount() const noexcept override { return WindProfile::kBeams; }
    [[nodiscard]] QUrl viewQml() const override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SnakeTaskView.qml")); }
    [[nodiscard]] QUrl planQml() const override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/FourBeamTaskPlan.qml")); }
    Q_INVOKABLE void setAzimuth(int index, double value)
    {
        if (plan_.setAzimuth(index, value)) angleChanged(QStringLiteral("世界方位角 %1").arg(index + 1), value);
    }
private:
    [[nodiscard]] double elevation() const { return plan_.elevation(); }
    void setElevation(double value)
    {
        if (plan_.setElevation(value)) angleChanged(QStringLiteral("世界高度角"), value);
    }
    [[nodiscard]] QVariantList azimuths() const { return plan_.azimuths(); }
    [[nodiscard]] QVariantMap preview() const { return plan_.preview(); }
    void refreshPlan() override
    {
        plan_.refresh(selectedGimbal(), holdTime());
        Q_EMIT planChanged();
    }
    [[nodiscard]] RunPlan buildPlan(GMBDeviceBase &gmb, std::chrono::milliseconds hold) const override
    {
        return plan_.build(gmb, hold);
    }
    DeviceCoro run(LockRequest, GMBDeviceBase &gmb, Cards cards, RunPlan plan, int accumSec,
                       std::optional<QDir> saveRoot) override
    {
        const auto lock = co_await HeldLock{};
        if (!prepareAll(cards, accumSec, lock))
            co_return;
        QDateTime sessionTime = beginSession();
        {
            const auto moved = co_await moveTo(lock, gmb, plan, 0);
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
                const auto moved = co_await moveTo(lock, gmb, plan, beam);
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
                const auto moved = co_await moveTo(lock, gmb, plan, beam);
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
    BeamPlan<WindProfile::kBeams> plan_{{0.0, 90.0, 180.0, 270.0}};
};
