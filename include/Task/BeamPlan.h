#pragma once
#include <array>
#include <QVariantList>
#include <QVariantMap>
#include "Task/RunPlan.h"

// 官邸私有持有的波束参数及预览工具；不决定任务类别、遍历次序或同步点。
// N 是具体任务的规格。预览和开采快照使用同一 RunPlanDetail::layout 校验路径。
template <std::size_t N>
class BeamPlan final
{
public:
    explicit BeamPlan(std::array<double, N> azimuths) : azimuths_(azimuths) {}
    [[nodiscard]] double elevation() const { return elevation_; }
    [[nodiscard]] QVariantList azimuths() const
    {
        QVariantList result;
        for (double value : azimuths_) result << value;
        return result;
    }
    bool setElevation(double value)
    {
        if (qFuzzyCompare(elevation_, value)) return false;
        elevation_ = value;
        return true;
    }
    bool setAzimuth(int index, double value)
    {
        if (index < 0 || index >= static_cast<int>(N) || qFuzzyCompare(azimuths_[index], value)) return false;
        azimuths_[index] = value;
        return true;
    }
    [[nodiscard]] RunPlan build(GMBDeviceBase &gmb, std::chrono::milliseconds hold) const
    {
        return RunPlan(values(), elevation_, gmb, hold);
    }
    void refresh(GMBDeviceBase *gmb, std::chrono::milliseconds hold)
    {
        QVariantList reachable, order, rows;
        QString hint = QStringLiteral("没有可选的云台");
        const bool slipRing = gmb && gmb->hasSlipRing();
        if (gmb)
        {
            const auto beams = RunPlanDetail::layout(values(), elevation_, *gmb, hold);
            const bool valid = RunPlanDetail::complete(beams);
            for (int i = 0; i < static_cast<int>(N); ++i)
            {
                const auto &beam = beams[i];
                const bool reach = beam.collector != nullptr;
                reachable << reach;
                if (valid) order << i;
                rows << QVariantMap{{"step", valid ? QString::number(i + 1) : QStringLiteral("—")},
                    {"worldAz", degrees(azimuths_[i])}, {"worldEl", degrees(elevation_)},
                    {"pan", degrees(beam.config.pan()) + (reach ? QString() : QStringLiteral("（超行程）"))},
                    {"tilt", degrees(beam.config.tilt())}};
            }
            hint = !valid ? QStringLiteral("有束够不着（×）：计划无效，开始会被拒绝。")
                : slipRing ? QStringLiteral("数字 = 行进顺序（即输入顺序）。本云台有滑环，可一直同向转，轮末跨零续转即可。")
                : QStringLiteral("数字 = 行进顺序（即输入顺序）。本云台无滑环，请参照表中云台水平角人工排成单调。");
        }
        preview_ = {{"reachable", reachable}, {"order", order}, {"rows", rows}, {"hint", hint}, {"slipRing", slipRing}};
    }
    [[nodiscard]] QVariantMap preview() const { return preview_; }

private:
    [[nodiscard]] QVector<double> values() const { return {azimuths_.begin(), azimuths_.end()}; }
    [[nodiscard]] static QString degrees(double value) { return QString::number(value, 'f', 2) + QStringLiteral("°"); }
    std::array<double, N> azimuths_;
    double elevation_ = 60;
    QVariantMap preview_; // 只缓存派生的布局结果，不另存参数或运行计划。
};
