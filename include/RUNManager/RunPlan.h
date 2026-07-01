#pragma once
#include <algorithm>
#include <QVector>
#include "Algorithm/SO3.h"          // Actuation / SO3 / WorldModel（世界↔云台换算就地写：toOrientation/inverse/toAngles）
#include "FrameProcessor/ProcessTask.h"  // ProfilePhase（每束在风廓线波束组里的角色）

// ============================================================
// RunPlan — 一次采集运行的"计划"：世界目标 → 已排序 / 已校验的云台波束序列（可迭代）
//
// 命名沿革：RunPlan 这个名字曾属于现在的 Task（旧名 RunPlan / GMBRunPlan，职责理清后改名
//   Task）。名字腾出来后专给这个"把世界系采集意图换算成云台指令"的运行计划。
//
// 职责单一：构造期借零位标定 zeroPose（Actuation）经 SO3 无状态变换把世界目标算成云台指令，排序、
//   校验，并按"目标数 ≥4 才反演风廓线 + 首/中/末"给每束定下 ProfilePhase——这些都是计划的结构属性，
//   收在此处。对外即一个**可迭代**的波束序列：`for (const auto& beam : plan)` 直接拿到 {云台指令
//   target, 真实世界朝向 world, 相位 phase}，协程无需再算下标 / 判首末 / 做坐标变换。
//
// 备注：随着角度类型整合，本类核心只剩"排序 + 校验 + 定相"——职责在变薄，后续或并入采集协程。
//
// 约定（与 SO3 / SiteCalibration 各算法完全一致）：ENU(东,北,天)；世界系 方位角(真北顺时针,°)、
//   高度角(°)；云台系 水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正。
// ============================================================
class RunPlan
{
public:
    // 一束：云台指令 target（{horizontal=水平角, vertical=俯仰角}）+ 对应真实世界朝向 world
    // （{[0]=方位角, [1]=高度角}，构造期 world.toAngles(Rpose·R_gimbal) 预算，喂 ProcessTask）+ 它在
    // 风廓线波束组里的角色 phase（None=不反演 / First / Middle / Last）。
    struct Beam
    {
        Actuation target; // 云台作动量（[0]=水平角 [1]=俯仰角）
        Actuation world;  // 世界系作动量（[0]=方位角 [1]=高度角 [2]=翻滚）
        ProfilePhase phase;
    };

    // 零位标定 zeroPose（Actuation：方位/高度/翻滚）+ 世界系目标（1 或 4 个方位，共用单一高度）算波束序列：
    // ① 按水平角升序排——云台无 359°→0° 跨越能力，跨零要逆时针绕近一圈，升序保证一轮扫描里每步都是
    // 小幅正向移动，把时间窗口压到最小（跨零那一跳只发生在轮与轮之间，落在测量窗口外）；
    // ② 校验每个俯仰角落在 [0,90]——越界（含为保持世界水平而需负俯仰）即 valid_=false，采集据此拒绝；
    // ③ 每束预算真实世界朝向（world.toAngles(Rpose·R_gimbal)）+ 定相位——目标数 ≥4 才反演风廓线（单轴 / 不足束 → 全
    //    None），否则首 First / 末 Last / 余 Middle。变换走 SO3 无状态自由函数，本 plan 只持结果。
    RunPlan(const Actuation &zeroPose, const QVector<double> &worldAzimuths, double worldElevation,
            const GimbalModel &model)
    {
        // 世界系 = 三正交轴虚拟云台；zeroPose/世界目标皆其作动量。基座零位朝向 Rpose 一次算好复用。
        const WorldModel world;
        const SO3 Rpose = world.toOrientation(zeroPose);
        const SO3 RposeInv = Rpose.inverse();

        QVector<Actuation> targets;
        targets.reserve(worldAzimuths.size());
        for (const double az : worldAzimuths) // 世界目标 → 云台指令：R_gimbal = R_pose⁻¹·R_world，再反解到云台作动量
            targets.push_back(model.toAngles(RposeInv * world.toOrientation({az, worldElevation})));
        std::sort(targets.begin(), targets.end(),
                  [](const Actuation &a, const Actuation &b) { return a[0] < b[0]; });

        valid_ = std::all_of(targets.cbegin(), targets.cend(), [](const Actuation &g) {
            return g[1] >= kTiltMin - kTiltEps && g[1] <= kTiltMax + kTiltEps;
        });

        const bool wantProfile = targets.size() >= 4; // 够 4 束才反演风廓线
        beams_.reserve(targets.size());
        for (const Actuation &t : targets) // 云台指令 → 真实世界朝向：R_world = R_pose·R_gimbal，再解回世界作动量
            beams_.push_back({t, world.toAngles(Rpose * model.toOrientation(t)),
                              wantProfile ? ProfilePhase::Middle : ProfilePhase::None});
        if (wantProfile) // n≥4 保证 front≠back：首束 First、末束 Last、其余维持 Middle
        {
            beams_.front().phase = ProfilePhase::First;
            beams_.back().phase = ProfilePhase::Last;
        }
    }

    // 全部 tilt 落在 [0,90] 才为 true；任一越界（负俯仰 / 超 90°）→ false，采集应拒绝执行。
    [[nodiscard]] bool valid() const noexcept { return valid_; }

    // 可迭代：range-for 直接遍历各束（{target, phase}），固化序列、只读。
    [[nodiscard]] auto begin() const noexcept { return beams_.cbegin(); }
    [[nodiscard]] auto end() const noexcept { return beams_.cend(); }
    [[nodiscard]] bool empty() const noexcept { return beams_.isEmpty(); }

private:
    // 云台俯仰物理范围（与 AppConfig::GMBMotor::vAngleMin/Max 一致），带极小容差吸收浮点噪声。
    static constexpr double kTiltMin = 0.0;
    static constexpr double kTiltMax = 90.0;
    static constexpr double kTiltEps = 1e-6;

    QVector<Beam> beams_; // 构造期固化：已按 pan 升序、已定相位的波束序列
    bool valid_ = false;  // 全部 tilt ∈ [0,90] 才为 true
};
