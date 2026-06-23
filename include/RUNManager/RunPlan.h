#pragma once
#include <algorithm>
#include <cmath>
#include <QVector>
#include "Algorithm/GimbalTransform.h" // 坐标变换算法集中在此（BaseToWorldRotation / WorldToGimbal）

// ============================================================
// RunPlan — 一次采集运行的"计划"：站点标定 + 世界系目标 + 云台↔世界 坐标变换
//
// 命名沿革：RunPlan 这个名字曾属于现在的 Task（旧名 RunPlan / PTZRunPlan，职责
//   理清后改名 Task，Device::cachedTask_ 也随之从 cachedPlan_ 更名）。名字腾出来后
//   专给这个"把世界系采集意图换算成云台指令"的运行计划。
//
// 它消费站点标定（零位方位角/高度角/翻滚角，即云台零位姿态），携带本次世界系目标
//   （四方位+单高度，或单方位+单高度）。坐标变换的数学本体不在这里——都集中到了
//   GimbalTransform（BaseToWorldRotation / WorldToGimbal / GimbalToWorld）；RunPlan 只负责
//   "建一次 R、对每个目标复用变换、排序 + 校验"这层编排，并对外转一手语义化接口。
//
// 约定（与 Geometry / GimbalTransform 各算法完全一致）：ENU(东,北,天)；世界系 方位角(真北顺时针,°)、
//   高度角(°)；云台系 水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正。
// ============================================================
class RunPlan
{
public:
    using Gimbal = GimbalTransform::GimbalAngles; ///< {pan, tilt}（水平角/俯仰角，°）
    using World = GimbalTransform::WorldDir;       ///< {azimuth, elevation}（方位角/高度角，°）

    // 标定 α₀/β/γ（°）+ 世界系目标：worldAzimuths 含 1 或 4 个方位，共用单一 elevation。
    // 构造期一次性把世界目标换算成云台指令并固化（gimbalTargets_）：① 按 pan 升序排——
    // 云台无 359°→0° 跨越能力，跨零要逆时针绕近一圈，升序保证一轮扫描里每步都是小幅
    // 正向移动，把时间窗口压到最小（跨零那一跳只发生在轮与轮之间，落在测量窗口外）；
    // ② 校验每个 tilt 落在 [0,90]——越界（含为保持世界水平而需负俯仰）即 valid_=false，
    // 采集任务据此拒绝执行。
    RunPlan(double zeroAzimuth, double zeroElevation, double zeroRoll,
            QVector<double> worldAzimuths, double worldElevation)
        : worldAz_(std::move(worldAzimuths)), worldEl_(worldElevation),
          R_(GimbalTransform::BaseToWorldRotation(zeroAzimuth, zeroElevation, zeroRoll))
    {
        computeTargets();
    }

    [[nodiscard]] const QVector<double> &worldAzimuths() const noexcept { return worldAz_; }
    [[nodiscard]] double worldElevation() const noexcept { return worldEl_; }

    // 已按 pan 升序排好的云台指令序列（构造期固化）——采集协程直接逐个喂 PTZAngleTask。
    [[nodiscard]] const QVector<Gimbal> &gimbalTargets() const noexcept { return gimbalTargets_; }

    // 全部 tilt 落在 [0,90] 才为 true；任一越界（负俯仰 / 超 90°）→ false，采集应拒绝执行。
    [[nodiscard]] bool valid() const noexcept { return valid_; }

    // 世界系 → 云台系：把"真实想指的方位角/高度角"换算成云台水平角/俯仰角指令。
    [[nodiscard]] Gimbal worldToGimbal(const double azimuth, const double elevation) const noexcept
    {
        return GimbalTransform::WorldToGimbal(R_, azimuth, elevation);
    }

    // 云台系 → 世界系：把云台水平角/俯仰角反算成真实方位角/高度角。
    [[nodiscard]] World gimbalToWorld(const double pan, const double tilt) const noexcept
    {
        return GimbalTransform::GimbalToWorld(R_, pan, tilt);
    }

private:
    // 云台俯仰物理范围（与 AppConfig::PTZMotor::vAngleMin/Max 一致），带极小容差吸收浮点噪声。
    static constexpr double kTiltMin = 0.0;
    static constexpr double kTiltMax = 90.0;
    static constexpr double kTiltEps = 1e-6;

    // 构造期：世界目标 → 云台指令 → 按 pan 升序 → 校验 tilt 范围。
    void computeTargets()
    {
        gimbalTargets_.reserve(worldAz_.size());
        for (const double az : worldAz_)
            gimbalTargets_.push_back(worldToGimbal(az, worldEl_));
        std::sort(gimbalTargets_.begin(), gimbalTargets_.end(),
                  [](const Gimbal &a, const Gimbal &b) { return a.pan < b.pan; });
        valid_ = true;
        for (const Gimbal &g : gimbalTargets_)
            if (g.tilt < kTiltMin - kTiltEps || g.tilt > kTiltMax + kTiltEps)
            {
                valid_ = false;
                break;
            }
    }

    QVector<double> worldAz_;       // 1 或 4 个世界系方位角（°）
    double worldEl_;                // 单一世界系高度角（°）
    Geometry::Mat3 R_;              // base→world 旋转（构造期建一次，供两向变换复用）
    QVector<Gimbal> gimbalTargets_; // 构造期固化：已按 pan 升序的云台指令序列
    bool valid_ = false;            // 全部 tilt ∈ [0,90] 才为 true
};
