#pragma once
#include <optional>
#include <utility>
#include <QVector>
#include "Algorithm/SO3.h"          // WorldModel（世界朝向即一台三正交轴虚拟云台的位姿）
#include "Device/GMBDevice.h"       // GMBDeviceBase::sortTargets（校验 + 排序都归设备）
#include "Algorithm/WindProfile.h" // kBeams（一组反演用几束——束数的唯一事实源）

// ============================================================
// RunPlan.h — 一次采集运行的**计划**：世界目标 → 已校验、已排序的云台作动量。
//
// **2026-09-06 拆成两版**（原先是一个通吃 1 或 4 个目标的 RunPlan）：`FixedAxisPlan`（定轴，
// 恰一个目标）与 `FourAxisPlan`（四轴，恰四个）。拆的理由不是代码复用，是**协程体也分了版本**
// ——单轴 / 循环四轴 / 蛇形四轴三条各有各的控制流，而计划的类型正好把"这条协程只收得下这种
// 计划"钉在编译期，误配不必等到运行期才发现。
//
// **职责只剩一件半**：把 UI 给的角度摆成一批世界朝向，交设备校验加排序，再摆成协程收得下的
// 形状。**反解与排序都已不在这儿**——安装标定连同逆运动学归设备（2026-09-11），校验与排序也
// 归设备（2026-09-12 `GMBDeviceBase::sortTargets`）。理由同一条：排序键是**云台系**的，而世界
// 角换云台角要安装标定，那是设备的私有属性；本类若自己排，就得先把标定与装配模型都要出来。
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
    // 两版计划共用的一步：把"一批方位角 + 一个共用高度角"摆成一批世界朝向，交给设备排。
    // **本函数自己不做任何几何**——它只是把 UI 的输入形状翻译成设备口收得下的形状。
    // 空 = 输入角越界（校验器本该拦下，此处是结构性兜底）或云台够不着其中某一个。
    [[nodiscard]] inline std::optional<QList<WorldModel>>
    layout(const QVector<double> &worldAzimuths, const double worldElevation,
           const GMBDeviceBase &gmb)
    {
        QList<WorldModel> targets;
        targets.reserve(worldAzimuths.size());
        for (const double az : worldAzimuths)
        {
            const auto world = WorldModel::at(az, worldElevation);
            if (!world)
                return std::nullopt;
            targets.push_back(*world);
        }
        return gmb.sortTargets(std::move(targets)); // 校验 + 排序一并归设备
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
        if (auto t = RunPlanDetail::layout({worldAzimuth}, worldElevation, gmb))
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
        if (auto t = RunPlanDetail::layout(worldAzimuths, worldElevation, gmb))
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
