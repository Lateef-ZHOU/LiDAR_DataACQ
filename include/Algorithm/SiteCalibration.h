#pragma once
#include <algorithm>
#include <cmath>
#include <QList>
#include <QVector>

#include "Algorithm/Geometry.h"

// ============================================================
// SiteCalibration — 站点标定估计（四点 → 零位三元组）
//
// 标定的本体是「云台零位（水平角=俯仰角=0）时 boresight 的世界姿态」三元组：零位方位角 /
// 高度角 / 翻滚角，用 Geometry::Angles 表示。已知水平角下手机测得各点方位/高度（Sample），四点
// 落在安装面内、绕水平轴 90° 等分，过定 3 个未知量，最小二乘抑噪反求三元组。
//
// 注：零位三元组 ↔ R 的正反角度变换（worldToGimbal / gimbalToWorld）已下沉为 Geometry 的无状态
// 自由函数（直接收零位 Angles + 方向 Angles），本类不再持 R / 不再做变换，只剩这一个估计算法。
//
// 约定：ENU(东,北,天)；方位角真北顺时针(°)、高度角(°)；水平角 pan 顺时针(俯视)增、俯仰角抬头为正。
// 声明与定义分开：类内只留声明，inline 定义集中在类外（header-only，单文件）。
// ============================================================
class SiteCalibration
{
public:
    struct Sample
    {
        double pan;       ///< 已知云台水平角 (°)，如 0/90/180/270
        double azimuth;   ///< 激光指向的世界系方位角 (°，真北顺时针)
        double elevation; ///< 激光指向的世界系高度角 (°，抬头为正)
    };

    // 估计结果：零位姿态（Angles，roll=翻滚）+ 拟合残差 + 有效性（四点近似共线 / 样本不足 → ok=false）。
    struct Estimate
    {
        Geometry::Angles pose;    ///< 零位姿态（horizontal=方位角 / vertical=高度角 / roll=翻滚角，°）
        double residualDeg = 0.0; ///< 拟合 RMS 残差 (°)，越小越可信
        bool ok = false;
    };

    // 四点 → 零位三元组（最小二乘）。N<3 / 四点近似共线 → ok=false。
    [[nodiscard]] static Estimate estimateFromSamples(const QList<Sample> &samples);
};

// ============================================================
// SiteCalibration — inline 实现（类外，header-only）
// ============================================================

inline SiteCalibration::Estimate SiteCalibration::estimateFromSamples(const QList<Sample> &samples)
{
    using Geometry::kPi;
    Estimate res;
    const int N = samples.size();
    if (N < 3) return res;

    constexpr double D2R = kPi / 180.0;
    constexpr double R2D = 180.0 / kPi;

    QList<Sample> s = samples;
    std::sort(s.begin(), s.end(),
              [](const Sample &a, const Sample &b) { return a.pan < b.pan; });

    QVector<Geometry::Vec3> d(N);
    for (int i = 0; i < N; ++i)
        d[i] = Geometry::UnitDir({s[i].azimuth, s[i].elevation}); // Sample → 世界系单位指向（roll 0）

    // 各点共面（安装面）→ 面法向 u = Σ 相邻指向叉积（绕一圈累加抑噪），归一并取上半球。
    Geometry::Vec3 u{0.0, 0.0, 0.0};
    for (int i = 0; i < N; ++i)
        u = u + Geometry::cross(d[i], d[(i + 1) % N]);
    const double un = Geometry::norm(u);
    if (un < 1e-9) return res; // 四点近似共线 → 面退化
    u = (1.0 / un) * u;
    if (u.z < 0.0) u = -1.0 * u;

    // 把法向 u 旋到 +z 的旋转 Rt（Rodrigues 闭式，绕 u×z）。
    const double gamma = std::acos(std::clamp(u.z, -1.0, 1.0));
    const double beta = std::atan2(u.x, u.y);
    const double sb = std::sin(beta), cb = std::cos(beta);
    const double sg = std::sin(gamma), cg = std::cos(gamma), omc = 1.0 - cg;
    const Geometry::Mat3 Rt{{{1.0 - omc * sb * sb, -omc * sb * cb,       sg * sb},
                             {-omc * sb * cb,       1.0 - omc * cb * cb,  sg * cb},
                             {-sg * sb,            -sg * cb,              cg}}};

    // 剩余绕 +z 方位 alpha0：各点拉平到 z=0 后与 pan 的相位差取圆均值。
    double sumSin = 0.0, sumCos = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const Geometry::Vec3 v = Geometry::transpose(Rt) * d[i];
        const double a0 = std::atan2(v.x, v.y) - s[i].pan * D2R;
        sumSin += std::sin(a0);
        sumCos += std::cos(a0);
    }
    const double alpha0 = std::atan2(sumSin, sumCos);

    // 残差：用估出的零位重建各点方向，与实测取夹角 RMS。
    double sse = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const double psi = alpha0 + s[i].pan * D2R;
        const Geometry::Vec3 m = Rt * Geometry::Vec3{std::sin(psi), std::cos(psi), 0.0};
        const double ang = std::acos(std::clamp(Geometry::dot(m, d[i]), -1.0, 1.0));
        sse += ang * ang;
    }

    // 零位旋转 R = Rt · Rz(-alpha0)，再分解回三元组——正是 Geometry::rotationFromAngles 的逆。
    res.pose = Geometry::anglesFromRotation(Rt * Geometry::rotZ(-alpha0));
    res.residualDeg = std::sqrt(sse / N) * R2D;
    res.ok = true;
    return res;
}
