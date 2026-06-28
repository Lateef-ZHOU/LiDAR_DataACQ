#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <QList>
#include <QVector>

#include "Algorithm/Geometry.h"

// ============================================================
// SiteCalibration — 站点标定（估计 + 应用合一的标定对象）
//
// 标定的本体是「云台零位（水平角=俯仰角=0）时 boresight 的世界姿态」三元组：零位方位角 /
// 高度角 / 翻滚角。本类把这一概念的两面合一：
//   · 估计面（静态）：四点（已知水平角下手机测得的方位/高度）→ 最小二乘反求三元组。
//     四点都落在安装面内、绕水平轴 90° 等分，过定 3 个未知量，抑噪。给 RUNDock 标定页用。
//   · 应用面（实例）：用三元组**构造**标定对象，构造期建一次 base→world 旋转 R，之后反复做
//     世界系 ↔ 云台系 角度变换。给 RunPlan 用（持一个 SiteCalibration 成员，逐目标复用）。
//
// 约定：ENU(东,北,天)；世界系 方位角(真北顺时针,°)、高度角(°)；云台系 水平角 pan 顺时针(俯视)
// 增、俯仰角 tilt 抬头为正；d_B=[sin pan·cos tilt, cos pan·cos tilt, sin tilt]，d_W=R·d_B、d_B=Rᵀ·d_W。
//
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

    // 应用面：由零位姿态构造，构造期建 base→world 旋转 R（三者全 0 → R=I）。
    explicit SiteCalibration(Geometry::Angles zeroPose);

    // 世界系 → 云台系：把"真实想指的世界朝向"换算成云台指令（d_B = Rᵀ·d_W）。入/出皆 Angles
    // （roll 不参与方向，输出留 0）；frame 含义由调用方按字段语境赋予。
    [[nodiscard]] Geometry::Angles worldToGimbal(Geometry::Angles world) const;

    // 云台系 → 世界系：把云台指令反算成真实世界朝向（d_W = R·d_B）。
    [[nodiscard]] Geometry::Angles gimbalToWorld(Geometry::Angles gimbal) const;

    // 估计面：四点 → 零位三元组（最小二乘）。N<3 / 四点近似共线 → ok=false。
    [[nodiscard]] static Estimate estimateFromSamples(const QList<Sample> &samples);

private:
    // 标定专属 no-roll 基（应用语义）：纯算法委托给 Geometry::OrthonormalFrame，本函数只负责
    // 应用决策——主参考世界天向，boresight 近竖直（gimbal-lock）退化时退回世界北。
    // 输出 (X0, b, Z0) 右手系，供"零位三元组 ↔ R"正反换算共用，确保两侧翻滚定义一致。
    static void noRollBasis(const double b[3], double X0[3], double Z0[3]);

    Geometry::Mat3 R_; // base→world 旋转（构造期建一次，供两向变换复用）
};

// ============================================================
// SiteCalibration — inline 实现（类外，header-only）
// ============================================================

inline void SiteCalibration::noRollBasis(const double b[3], double X0[3], double Z0[3])
{
    const Geometry::Vec3 fwd{b[0], b[1], b[2]};
    Geometry::Vec3 right, up;
    if (!Geometry::OrthonormalFrame(fwd, {0.0, 0.0, 1.0}, right, up)) // 世界天向
        Geometry::OrthonormalFrame(fwd, {0.0, 1.0, 0.0}, right, up);  // gimbal-lock 退回世界北
    X0[0] = right.x; X0[1] = right.y; X0[2] = right.z;
    Z0[0] = up.x;    Z0[1] = up.y;    Z0[2] = up.z;
}

inline SiteCalibration::SiteCalibration(const Geometry::Angles zeroPose)
{
    const double phi = zeroPose.roll * (Geometry::kPi / 180.0);

    const Geometry::Vec3 bv = Geometry::UnitDir(zeroPose.horizontal, zeroPose.vertical);
    const double b[3] = {bv.x, bv.y, bv.z};

    double X0[3], Z0[3];
    noRollBasis(b, X0, Z0);
    const double c = std::cos(phi), s = std::sin(phi);

    for (int r = 0; r < 3; ++r)
    {
        R_.m[r][0] = c * X0[r] + s * Z0[r];
        R_.m[r][1] = b[r];
        R_.m[r][2] = -s * X0[r] + c * Z0[r];
    }
}

inline Geometry::Angles SiteCalibration::worldToGimbal(const Geometry::Angles world) const
{
    const Geometry::Vec3 d = Geometry::UnitDir(world.horizontal, world.vertical);
    const Geometry::Vec3 b{R_.m[0][0] * d.x + R_.m[1][0] * d.y + R_.m[2][0] * d.z,
                           R_.m[0][1] * d.x + R_.m[1][1] * d.y + R_.m[2][1] * d.z,
                           R_.m[0][2] * d.x + R_.m[1][2] * d.y + R_.m[2][2] * d.z};
    return {Geometry::DirHoriz(b), Geometry::DirVert(b)};
}

inline Geometry::Angles SiteCalibration::gimbalToWorld(const Geometry::Angles gimbal) const
{
    const Geometry::Vec3 d = Geometry::UnitDir(gimbal.horizontal, gimbal.vertical);
    const Geometry::Vec3 w{R_.m[0][0] * d.x + R_.m[0][1] * d.y + R_.m[0][2] * d.z,
                           R_.m[1][0] * d.x + R_.m[1][1] * d.y + R_.m[1][2] * d.z,
                           R_.m[2][0] * d.x + R_.m[2][1] * d.y + R_.m[2][2] * d.z};
    return {Geometry::DirHoriz(w), Geometry::DirVert(w)};
}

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

    QVector<std::array<double, 3>> d(N);
    for (int i = 0; i < N; ++i)
    {
        const Geometry::Vec3 v = Geometry::UnitDir(s[i].azimuth, s[i].elevation);
        d[i] = {v.x, v.y, v.z};
    }

    double ux = 0.0, uy = 0.0, uz = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const auto &a = d[i];
        const auto &b = d[(i + 1) % N];
        ux += a[1] * b[2] - a[2] * b[1];
        uy += a[2] * b[0] - a[0] * b[2];
        uz += a[0] * b[1] - a[1] * b[0];
    }
    const double un = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (un < 1e-9) return res;
    ux /= un; uy /= un; uz /= un;
    if (uz < 0.0) { ux = -ux; uy = -uy; uz = -uz; }

    const double gamma = std::acos(std::clamp(uz, -1.0, 1.0));
    const double beta = std::atan2(ux, uy);

    const double sb = std::sin(beta), cb = std::cos(beta);
    const double sg = std::sin(gamma), cg = std::cos(gamma), omc = 1.0 - cg;
    const double Rt[3][3] = {
        {1.0 - omc * sb * sb, -omc * sb * cb,      sg * sb},
        {-omc * sb * cb,       1.0 - omc * cb * cb, sg * cb},
        {-sg * sb,            -sg * cb,             cg}};

    double sumSin = 0.0, sumCos = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const double vx = Rt[0][0] * d[i][0] + Rt[1][0] * d[i][1] + Rt[2][0] * d[i][2];
        const double vy = Rt[0][1] * d[i][0] + Rt[1][1] * d[i][1] + Rt[2][1] * d[i][2];
        const double a0 = std::atan2(vx, vy) - s[i].pan * D2R;
        sumSin += std::sin(a0);
        sumCos += std::cos(a0);
    }
    const double alpha0 = std::atan2(sumSin, sumCos);

    double sse = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const double psi = alpha0 + s[i].pan * D2R;
        const double hx = std::sin(psi), hy = std::cos(psi);
        const double mx = Rt[0][0] * hx + Rt[0][1] * hy;
        const double my = Rt[1][0] * hx + Rt[1][1] * hy;
        const double mz = Rt[2][0] * hx + Rt[2][1] * hy;
        const double dot = mx * d[i][0] + my * d[i][1] + mz * d[i][2];
        const double ang = std::acos(std::clamp(dot, -1.0, 1.0));
        sse += ang * ang;
    }

    const double caz = std::cos(alpha0), saz = std::sin(alpha0);
    const double Ry[3][3] = {{caz, saz, 0.0}, {-saz, caz, 0.0}, {0.0, 0.0, 1.0}};
    double R[3][3];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            R[r][c] = Rt[r][0] * Ry[0][c] + Rt[r][1] * Ry[1][c] + Rt[r][2] * Ry[2][c];
    const double bdir[3] = {R[0][1], R[1][1], R[2][1]};
    const double Xb[3]   = {R[0][0], R[1][0], R[2][0]};
    double X0[3], Z0[3];
    noRollBasis(bdir, X0, Z0);
    res.pose.horizontal = Geometry::DirHoriz({bdir[0], bdir[1], bdir[2]});
    res.pose.vertical = Geometry::DirVert({bdir[0], bdir[1], bdir[2]});
    res.pose.roll = std::atan2(Xb[0] * Z0[0] + Xb[1] * Z0[1] + Xb[2] * Z0[2],
                               Xb[0] * X0[0] + Xb[1] * X0[1] + Xb[2] * X0[2]) * R2D;
    res.residualDeg = std::sqrt(sse / N) * R2D;
    res.ok = true;
    return res;
}
