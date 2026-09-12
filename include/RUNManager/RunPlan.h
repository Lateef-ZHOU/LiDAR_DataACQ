#pragma once
#include <algorithm>
#include <optional>
#include <QVector>
#include "Algorithm/SO3.h"          // WorldModel（世界朝向即一台三正交轴虚拟云台的位姿）
#include "Device/GMBDevice.h"       // GMBDeviceBase::solve（安装标定 + 逆运动学归设备）
#include "Algorithm/WindProfile.h" // kBeams（一组反演用几束——束数的唯一事实源）

// ============================================================
// RunPlan.h — 一次采集运行的**计划**：世界目标 → 已校验、已排序的云台作动量。
//
// **2026-09-06 拆成两版**（原先是一个通吃 1 或 4 个目标的 RunPlan）：`FixedAxisPlan`（定轴，
// 恰一个目标）与 `FourAxisPlan`（四轴，恰四个）。拆的理由不是代码复用，是**协程体也分了版本**
// ——单轴 / 循环四轴 / 蛇形四轴三条各有各的控制流，而计划的类型正好把"这条协程只收得下这种
// 计划"钉在编译期，误配不必等到运行期才发现。
//
// **职责只有两件半**：校验（够不着即整计划无效）、排序（四轴按云台水平角升序）、以及把结果
// 摆成协程收得下的形状。**反解本身已不在这儿**（2026-09-11）——安装标定连同逆运动学都归了设备
// （`GMBDeviceBase::solve`），本类只是**建表方**：拿设备的换算当校验器与排序键。
// **存的是世界角，排的是云台角**：协程拿到什么就 `moveTo(什么)`，而 `moveTo` 收世界角；但排序
// 键必须是云台水平角——本云台无滑环跨不过 360°，而**世界方位角升序 ≠ 云台水平角升序**（安装一
// 旋转，圆序只是被转了个相位）。两者不同源，故一个当键、一个入库。
// **遍历顺序与同步位不在这儿**——那是任务的形状，归协程体：循环四轴走 0,1,2,3 循环，蛇形四轴
// 走 0,1,2,3,2,1,0,… 往复。
//
// **蛇形的由来**：本云台无滑环，跨不过 360°。升序排列保证一轮里每步都是小幅正向移动，代价是
// 轮末要逆时针绕回近一圈（用户反映效率太低）。蛇形连那一跳也省掉——走到端点就掉头往回采。
//
// 约定（与 SO3 / SiteCalibration 各算法一致）：ENU(东,北,天)；世界系方位角(真北顺时针,°)、
// 高度角(°)；云台系水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正。
// ============================================================

namespace RunPlanDetail
{
    // 两版计划共用的一步：**校验 + 排序**，产出一批可直接交给 `moveTo` 的世界目标。
    // **校验**：`gmb.solve` 返空即够不着（关节作动范围是装配模型的职责，如为保持世界水平需负
    // 俯仰），任一空即整计划作废——**在任何东西动起来之前**就报，这是本类存在的主要理由。
    // **排序**：键取云台的**第一根轴**（pan-tilt 上即水平角），入库的却是世界朝向——两者不同
    // 源，见类注。本层拿到的是擦除过的 `GimbalModel`（族基不知道型号），故只能按轴序读；
    // "第一根轴就是转圈那根"对任何云台都成立（PoE 的轴序即装配顺序）。
    [[nodiscard]] inline std::optional<QVector<WorldModel>>
    solve(const QVector<double> &worldAzimuths, const double worldElevation,
          const GMBDeviceBase &gmb)
    {
        QVector<QPair<double, WorldModel>> keyed; // {云台第一轴（排序键）, 世界朝向（入库）}
        keyed.reserve(worldAzimuths.size());
        for (const double az : worldAzimuths)
        {
            const auto world = WorldModel::at(az, worldElevation);
            if (!world)
                return std::nullopt; // 输入角自己就越界（校验器本该拦下，此处是结构性兜底）
            const auto act = gmb.solve(*world);
            if (!act)
                return std::nullopt; // 云台够不着 → 整计划作废
            keyed.push_back({act->axis(0).value(), *world});
        }
        std::sort(keyed.begin(), keyed.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });

        QVector<WorldModel> targets;
        targets.reserve(keyed.size());
        for (auto &k : keyed)
            targets.push_back(std::move(k.second));
        return targets;
    }
} // namespace RunPlanDetail

// ── FixedAxisPlan：定轴计划——一个世界目标，云台到位后就不再动。
//    永不发同步位（一个方位解不出风廓线：反演至少要 4 个互异方位），故本类连束的概念都不需要，
//    只出一个作动量。
class FixedAxisPlan final
{
public:
    FixedAxisPlan(const double worldAzimuth, const double worldElevation, const GMBDeviceBase &gmb)
    {
        if (auto t = RunPlanDetail::solve({worldAzimuth}, worldElevation, gmb))
        {
            target_ = std::move((*t)[0]);
            valid_ = true;
        }
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    // **世界目标**（交给 `moveTo`，由设备连同安装标定一并换算）。
    [[nodiscard]] const WorldModel &target() const noexcept { return target_; }

private:
    WorldModel target_{};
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

    FourAxisPlan(const QVector<double> &worldAzimuths, const double worldElevation,
                 const GMBDeviceBase &gmb)
    {
        if (worldAzimuths.size() != kBeams)
            return; // 目标数不对 → 无效（本类只受理恰好四个）
        if (auto t = RunPlanDetail::solve(worldAzimuths, worldElevation, gmb))
        {
            targets_ = std::move(*t);
            valid_ = true;
        }
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    // 第 i 束的**世界朝向**（i ∈ [0, kBeams)，已按**云台第一轴**升序）。遍历顺序归协程体。
    [[nodiscard]] const WorldModel &operator[](const int i) const { return targets_[i]; }

private:
    QVector<WorldModel> targets_;
    bool valid_ = false;
};
