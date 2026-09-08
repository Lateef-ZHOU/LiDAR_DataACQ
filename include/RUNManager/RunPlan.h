#pragma once
#include <algorithm>
#include <optional>
#include <QVector>
#include "Algorithm/SO3.h"          // Actuation / SO3 / WorldModel / GimbalModel
#include "Algorithm/WindProfile.h" // kBeams（一组反演用几束——束数的唯一事实源）

// ============================================================
// RunPlan.h — 一次采集运行的**计划**：世界目标 → 已校验、已排序的云台作动量。
//
// **2026-09-06 拆成两版**（原先是一个通吃 1 或 4 个目标的 RunPlan）：`FixedAxisPlan`（定轴，
// 恰一个目标）与 `FourAxisPlan`（四轴，恰四个）。拆的理由不是代码复用，是**协程体也分了版本**
// ——单轴 / 循环四轴 / 蛇形四轴三条各有各的控制流，而计划的类型正好把"这条协程只收得下这种
// 计划"钉在编译期，误配不必等到运行期才发现。
//
// **职责只有两件半**：反解（世界目标经零位标定换算成云台作动量）、校验（够不着即整计划无效）、
// 排序（四轴按水平角升序）。**遍历顺序与同步位不在这儿**——那是任务的形状，归协程体：循环四轴
// 走 0,1,2,3 循环，蛇形四轴走 0,1,2,3,2,1,0,… 往复。
//
// **蛇形的由来**：本云台无滑环，跨不过 360°。升序排列保证一轮里每步都是小幅正向移动，代价是
// 轮末要逆时针绕回近一圈（用户反映效率太低）。蛇形连那一跳也省掉——走到端点就掉头往回采。
//
// 约定（与 SO3 / SiteCalibration 各算法一致）：ENU(东,北,天)；世界系方位角(真北顺时针,°)、
// 高度角(°)；云台系水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正。
// ============================================================

namespace RunPlanDetail
{
    // 两版计划共用的一步：世界目标 → 云台作动量，按水平角升序。
    // **范围校验在 model.toAngles 内**（关节作动范围是 GimbalModel 的职责，越界——如为保持世界
    // 水平需负俯仰——返 nullopt），任一 nullopt 即整计划无效。
    // 世界系 = 三正交轴虚拟云台；zeroPose 与世界目标皆其作动量。基座零位朝向 Rpose 一次算好复用。
    [[nodiscard]] inline std::optional<QVector<Actuation>>
    solve(const Actuation &zeroPose, const QVector<double> &worldAzimuths,
          const double worldElevation, const GimbalModel &model)
    {
        const WorldModel world;
        const SO3 Rpose = world.toOrientation(zeroPose);
        const SO3 RposeInv = Rpose.inverse();

        QVector<Actuation> targets;
        targets.reserve(worldAzimuths.size());
        for (const double az : worldAzimuths) // R_gimbal = R_pose⁻¹·R_world，再反解到云台作动量
        {
            auto t = model.toAngles(RposeInv * world.toOrientation({az, worldElevation}));
            if (!t)
                return std::nullopt; // 云台够不着 → 整计划作废
            targets.push_back(std::move(*t));
        }
        std::sort(targets.begin(), targets.end(),
                  [](const Actuation &a, const Actuation &b) { return a[0] < b[0]; });
        return targets;
    }
} // namespace RunPlanDetail

// ── FixedAxisPlan：定轴计划——一个世界目标，云台到位后就不再动。
//    永不发同步位（一个方位解不出风廓线：反演至少要 4 个互异方位），故本类连束的概念都不需要，
//    只出一个作动量。
class FixedAxisPlan final
{
public:
    FixedAxisPlan(const Actuation &zeroPose, const double worldAzimuth, const double worldElevation,
                  const GimbalModel &model)
    {
        if (auto t = RunPlanDetail::solve(zeroPose, {worldAzimuth}, worldElevation, model))
        {
            target_ = std::move((*t)[0]);
            valid_ = true;
        }
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    [[nodiscard]] const Actuation &target() const noexcept { return target_; }

private:
    Actuation target_{};
    bool valid_ = false;
};

// ── FourAxisPlan：四轴计划——四个世界方位共用一个高度角，已按水平角升序固化。
//    束数不在本类硬编，直取 WindProfile::kBeams（见下）。
class FourAxisPlan final
{
public:
    // 束数直取算法层的唯一事实源：它同时是 Calc 的下限与处理器的环长，三处必须一致
    // （见 WindProfile::kBeams 的注）。**这不是巧合，是同一个数**：协程的同步位间隔正建立在
    // "计划束数 == 环长"上——首个同步位落在第 N 次写入，N 格环遂必被本轮写满。
    static constexpr int kBeams = WindProfile::kBeams;

    FourAxisPlan(const Actuation &zeroPose, const QVector<double> &worldAzimuths,
                 const double worldElevation, const GimbalModel &model)
    {
        if (worldAzimuths.size() != kBeams)
            return; // 目标数不对 → 无效（本类只受理恰好四个）
        if (auto t = RunPlanDetail::solve(zeroPose, worldAzimuths, worldElevation, model))
        {
            targets_ = std::move(*t);
            valid_ = true;
        }
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    // 第 i 束的云台作动量（i ∈ [0, kBeams)，已按水平角升序）。遍历顺序归协程体。
    [[nodiscard]] const Actuation &operator[](const int i) const { return targets_[i]; }

private:
    QVector<Actuation> targets_;
    bool valid_ = false;
};
