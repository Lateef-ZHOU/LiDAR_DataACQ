#pragma once
#include <optional>
#include <utility>
#include <QVector>
#include "Algorithm/SO3.h"          // WorldModel（世界朝向即一台三正交轴虚拟云台的位姿）
#include <memory>
#include <QList>
#include "Device/GMBDevice.h"       // GMBDeviceBase::gimbalOf / collectorFor（换算、造斗都归设备族）
#include "Algorithm/WindProfile.h" // kBeams（一组反演用几束——束数的唯一事实源）

// ============================================================
// RunPlan.h — 一次采集运行的**计划**：世界目标 → 已校验的云台收集器（按输入顺序）。
//
// **2026-09-06 拆成两版**（原先是一个通吃 1 或 4 个目标的 RunPlan）：`FixedAxisPlan`（定轴，
// 恰一个目标）与 `FourAxisPlan`（四轴，恰四个）。拆的理由不是代码复用，是**协程体也分了版本**
// ——单轴 / 循环四轴 / 蛇形四轴三条各有各的控制流，而计划的类型正好把"这条协程只收得下这种
// 计划"钉在编译期，误配不必等到运行期才发现。
//
// **职责只剩一件半**：把 UI 给的世界角逐个换成云台位形（族基 `gimbalOf`），再**按输入顺序**逐个造斗（族口
// `collectorFor`，官邸查行程），摆成协程收得下的形状。**几何一点都不在这儿**。
//
// **计划持的是斗，不是角度**（2026-09-12）：下单这件事在建表那一刻就做完了，协程按序取用即可。
// "够不着"在**任何东西动起来之前**就报——任一只造不出即无效计划；协程体不再认识世界角，
// 它只管"把这只斗交给等待器"。
// **斗是原型不是一次性的**：`Device::start` 照 `makeSelf()` 现造本次那只，故同一只原型可以被
// 反复下单（四轴循环每轮都用同一批）。
// **行进顺序由人工排**（2026-09-16 用户：删 sortTargets——族基按水平角排序，等于替官邸假定位形不越过 ±90°）：
// 计划照 UI 输入的先后原样走。任务页的计划表列出每束换算后的云台角，供人工排成水平角单调（无滑环的云台，
// 跨不过 360°；而世界方位角升序 ≠ 云台水平角升序，安装一旋转圆序就被转了相位）。将来要自动排，归官邸。
// **遍历顺序与同步位不在这儿**——那是任务的形状，归协程体：循环四轴走 0,1,2,3 循环，蛇形四轴
// 走 0,1,2,3,2,1,0,… 往复。
//
// **蛇形的由来**：没有滑环的云台跨不过 360°（见族口 GMBDeviceBase::hasSlipRing）。输入排成水平角单调时一轮里每步都是小幅同向移动，代价是
// 轮末要逆时针绕回近一圈（用户反映效率太低）。蛇形连那一跳也省掉——走到端点就掉头往回采。
//
// 约定（与 SO3 / SiteCalibration 各算法一致）：ENU(东,北,天)；世界系方位角(真北顺时针,°)、
// 高度角(°)；云台系水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正。
// ============================================================

namespace RunPlanDetail
{
    // 两版计划共用的一步：逐个换位形 → 按输入顺序逐个造斗。
    // **本函数自己不做任何几何**：它只把 UI 的输入形状（一批方位角 + 一个共用高度角）翻译成
    // 设备族口收得下的形状，剩下的全是设备族的事。
    // 空 = 输入角越界（校验器本该拦下，此处是结构性兜底）／解不出位形或位形超出本台行程（官邸拒收，一样是空斗）。
    // **收非 const 引用**：造斗不是只读动作（族口 `collectorFor` 要读官邸的可变出生属性）。
    [[nodiscard]] inline std::optional<QList<std::shared_ptr<const GMBCollector>>>
    layout(const QVector<double> &worldAzimuths, const double worldElevation, GMBDeviceBase &gmb)
    {
        QList<std::shared_ptr<const GMBCollector>> collectors; // 按 UI 输入的先后 = 行进顺序（人工排）
        collectors.reserve(worldAzimuths.size());
        for (const double az : worldAzimuths)
        {
            const auto world = WorldModel::at(az, worldElevation);
            if (!world)
                return std::nullopt;
            auto collector = gmb.collectorFor(gmb.gimbalOf(*world)); // 世界角 → 位形 → 斗
            if (!collector)
                return std::nullopt; // 解不出位形，或超出本台行程：官邸拒收
            collectors.push_back(std::move(collector));
        }
        return collectors;
    }
} // namespace RunPlanDetail

// ── FixedAxisPlan：定轴计划——一个世界目标，云台到位后就不再动。
//    永不发同步位（一个方位解不出风廓线：反演至少要 4 个互异方位），故本类连束的概念都不需要，
//    只出一个作动量。
class FixedAxisPlan final
{
public:
    FixedAxisPlan(const double worldAzimuth, const double worldElevation, GMBDeviceBase &gmb)
    {
        if (auto t = RunPlanDetail::layout({worldAzimuth}, worldElevation, gmb))
        {
            target_ = std::move((*t)[0]);
            valid_ = true;
        }
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    // 本计划唯一那只斗（下好单的原型，直接交等待器）。
    [[nodiscard]] const std::shared_ptr<const GMBCollector> &target() const noexcept
    {
        return target_;
    }

private:
    std::shared_ptr<const GMBCollector> target_;
    bool valid_ = false;
};

// ── FourAxisPlan：四轴计划——四个世界方位共用一个高度角，按输入顺序固化（行进顺序人工排）。
//    束数不在本类硬编，直取 WindProfile::kBeams（见下）。
class FourAxisPlan final
{
public:
    // 束数直取算法层的唯一事实源：它同时是 Calc 的下限与处理器的环长，三处必须一致
    // （见 WindProfile::kBeams 的注）。**这不是巧合，是同一个数**：协程的同步位间隔正建立在
    // "计划束数 == 环长"上——首个同步位落在第 N 次写入，N 格环遂必被本轮写满。
    static constexpr int kBeams = WindProfile::kBeams;

    FourAxisPlan(const QVector<double> &worldAzimuths, const double worldElevation,
                 GMBDeviceBase &gmb)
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
    // 第 i 束那只斗（i ∈ [0, kBeams)，按输入顺序）。遍历顺序归协程体。
    [[nodiscard]] const std::shared_ptr<const GMBCollector> &operator[](const int i) const
    {
        return targets_[i];
    }

private:
    QList<std::shared_ptr<const GMBCollector>> targets_;
    bool valid_ = false;
};
