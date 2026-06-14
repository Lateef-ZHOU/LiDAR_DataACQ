#pragma once
#include <algorithm>
#include <cmath>
#include <QVector>

// ============================================================
// RunPlan — 一次采集运行的"计划"：站点标定 + 世界系目标 + 云台↔世界 坐标变换
//
// 命名沿革：RunPlan 这个名字曾属于现在的 Task（旧名 RunPlan / PTZRunPlan，职责
//   理清后改名 Task，Device::cachedTask_ 也随之从 cachedPlan_ 更名）。名字腾出来后
//   专给这个"把世界系采集意图换算成云台指令"的运行计划。
//
// 它消费站点标定（α₀ 零位航向、β 倾斜方位[高边]、γ 倾斜角），携带本次世界系目标
//   （四水平+单垂直，或单水平+单垂直），并提供两个方向的坐标变换：
//     · worldToGimbal(longitude, latitude) → (pan, tilt)  下发云台指令用
//     · gimbalToWorld(pan, tilt)           → (longitude, latitude)  读回真实指向用
//
// 约定（与 LidarToolkit::EstimateSiteCalib / CalcWindProfile 完全一致）：
//   ENU(东,北,天)；longitude=方位角(真北顺时针,°)，latitude=仰角(°)；
//   云台 pan 顺时针(俯视)增、tilt 抬头为正；d_B=[sin p·cos t, cos p·cos t, sin t]。
//   基座→世界 R = R_tilt(β,γ)·R_yaw(α₀)，故 d_W = R·d_B、d_B = Rᵀ·d_W。
// ============================================================
class RunPlan
{
public:
    struct Gimbal {
        double pan;  ///< 云台水平角（°）
        double tilt; ///< 云台俯仰角（°）
    };
    struct World {
        double longitude; ///< 世界方位角（°，真北顺时针）
        double latitude;  ///< 世界仰角（°）
    };

    // 标定 α₀/β/γ（°）+ 世界系目标：worldAzimuths 含 1 或 4 个方位，共用单一 elevation。
    // 构造期一次性把世界目标换算成云台指令并固化（gimbalTargets_）：① 按 pan 升序排——
    // 云台无 359°→0° 跨越能力，跨零要逆时针绕近一圈，升序保证一轮扫描里每步都是小幅
    // 正向移动，把时间窗口压到最小（跨零那一跳只发生在轮与轮之间，落在测量窗口外）；
    // ② 校验每个 tilt 落在 [0,90]——越界（含为保持世界水平而需负俯仰）即 valid_=false，
    // 采集任务据此拒绝执行。
    RunPlan(double zeroHeading, double tiltAzimuth, double tiltMagnitude,
            QVector<double> worldAzimuths, double worldElevation)
        : worldAz_(std::move(worldAzimuths)), worldEl_(worldElevation)
    {
        buildRotation(zeroHeading, tiltAzimuth, tiltMagnitude);
        computeTargets();
    }

    [[nodiscard]] const QVector<double> &worldAzimuths() const noexcept { return worldAz_; }
    [[nodiscard]] double worldElevation() const noexcept { return worldEl_; }

    // 已按 pan 升序排好的云台指令序列（构造期固化）——采集协程直接逐个喂 PTZAngleTask。
    [[nodiscard]] const QVector<Gimbal> &gimbalTargets() const noexcept { return gimbalTargets_; }

    // 全部 tilt 落在 [0,90] 才为 true；任一越界（负俯仰 / 超 90°）→ false，采集应拒绝执行。
    [[nodiscard]] bool valid() const noexcept { return valid_; }

    // 世界系 → 云台系：把"真实想指的方位/仰角"换算成云台 pan/tilt 指令。
    [[nodiscard]] Gimbal worldToGimbal(double longitude, double latitude) const noexcept
    {
        const double az = longitude * D2R, el = latitude * D2R, cE = std::cos(el);
        const double d[3] = {std::sin(az) * cE, std::cos(az) * cE, std::sin(el)};
        // d_B = Rᵀ·d_W —— R 的各列点 d
        const double bx = R_[0][0] * d[0] + R_[1][0] * d[1] + R_[2][0] * d[2];
        const double by = R_[0][1] * d[0] + R_[1][1] * d[1] + R_[2][1] * d[2];
        const double bz = R_[0][2] * d[0] + R_[1][2] * d[1] + R_[2][2] * d[2];
        return {wrap360(std::atan2(bx, by) * R2D), std::asin(clamp1(bz)) * R2D};
    }

    // 云台系 → 世界系：把云台 pan/tilt 反算成真实方位/仰角。
    [[nodiscard]] World gimbalToWorld(double pan, double tilt) const noexcept
    {
        const double p = pan * D2R, t = tilt * D2R, cT = std::cos(t);
        const double b[3] = {std::sin(p) * cT, std::cos(p) * cT, std::sin(t)};
        // d_W = R·d_B —— R 的各行点 b
        const double wx = R_[0][0] * b[0] + R_[0][1] * b[1] + R_[0][2] * b[2];
        const double wy = R_[1][0] * b[0] + R_[1][1] * b[1] + R_[1][2] * b[2];
        const double wz = R_[2][0] * b[0] + R_[2][1] * b[1] + R_[2][2] * b[2];
        return {wrap360(std::atan2(wx, wy) * R2D), std::asin(clamp1(wz)) * R2D};
    }

private:
    static constexpr double PI = 3.14159265358979323846;
    static constexpr double D2R = PI / 180.0;
    static constexpr double R2D = 180.0 / PI;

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

    static double clamp1(const double x) noexcept { return x < -1.0 ? -1.0 : (x > 1.0 ? 1.0 : x); }
    static double wrap360(double deg) noexcept
    {
        deg = std::fmod(deg, 360.0);
        return deg < 0.0 ? deg + 360.0 : deg;
    }

    // R = R_tilt(β,γ)·R_yaw(α₀)，base→world（与标定估计同构，第三列即安装面法向 u）。
    void buildRotation(const double a0deg, const double betadeg, const double gammadeg) noexcept
    {
        const double a = a0deg * D2R, b = betadeg * D2R, g = gammadeg * D2R;
        const double ca = std::cos(a), sa = std::sin(a);
        const double Ry[3][3] = {{ca, sa, 0.0}, {-sa, ca, 0.0}, {0.0, 0.0, 1.0}};
        const double sb = std::sin(b), cb = std::cos(b), sg = std::sin(g), cg = std::cos(g), omc = 1.0 - cg;
        const double Rt[3][3] = {
            {1.0 - omc * sb * sb, -omc * sb * cb, sg * sb},
            {-omc * sb * cb, 1.0 - omc * cb * cb, sg * cb},
            {-sg * sb, -sg * cb, cg}};
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
            {
                double s = 0.0;
                for (int k = 0; k < 3; ++k)
                    s += Rt[r][k] * Ry[k][c];
                R_[r][c] = s;
            }
    }

    QVector<double> worldAz_;       // 1 或 4 个世界方位（°）
    double worldEl_;                // 单一世界仰角（°）
    double R_[3][3]{};              // base→world 旋转
    QVector<Gimbal> gimbalTargets_; // 构造期固化：已按 pan 升序的云台指令序列
    bool valid_ = false;            // 全部 tilt ∈ [0,90] 才为 true
};
