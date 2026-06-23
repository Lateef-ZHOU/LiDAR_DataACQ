#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <QList>
#include <QVector>

#include "Algorithm/Geometry.h"

// ============================================================
// SiteCalib — 站点标定
//
// 把"激光指向随水平角旋转扫出的倾斜圆"反求成三个安装参数。每个测量点在已知水平角下、
// 由手机水平仪读出激光指向的方位角(罗盘)+ 高度角(倾角)。俯仰角恒为 0：四点都落在安装面
// 内、绕水平轴 90° 等分，过定 3 个未知量 (α₀, β, γ)，最小二乘抑噪。约定与 WindProfile /
// GimbalTransform 一致：方位真北顺时针，ENU(东,北,天)；水平角顺时针(俯视)增。
// ============================================================
namespace SiteCalib
{
    struct Sample
    {
        double pan;       ///< 已知云台水平角 (°)，如 0/90/180/270
        double azimuth;   ///< 激光指向的世界系方位角 (°，真北顺时针)
        double elevation; ///< 激光指向的世界系高度角 (°，抬头为正)
    };

    // 标定输出统一用"云台零位(水平角=俯仰角=0)时的世界系姿态"三元组表示：boresight 指向
    // (方位角, 高度角) + 绕 boresight 的翻滚角。它与 (α₀,β,γ) 是同一个 SO(3) 的两种参数化，
    // 互为无损双射；选它是因为雷达罩顶与激光平行时，用户在零位用手机一次就能(粗略)读出这三个数。
    struct Result
    {
        double zeroAzimuth = 0.0;   ///< 零位方位角 (°，真北顺时针)
        double zeroElevation = 0.0; ///< 零位高度角 (°，抬头为正)
        double zeroRoll = 0.0;      ///< 零位翻滚角 (°，绕 boresight；右高左低为正)
        double residualDeg = 0.0;   ///< 拟合 RMS 残差 (°)，越小越可信
        bool ok = false;            ///< 四点近似共线 / 样本不足时为 false
    };

    [[nodiscard]] inline Result Estimate(const QList<Sample> &samples)
    {
        using Geometry::kPi;
        using Geometry::detail::noRollBasis;
        Result res;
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
        res.zeroAzimuth = Geometry::DirHoriz({bdir[0], bdir[1], bdir[2]});
        res.zeroElevation = Geometry::DirVert({bdir[0], bdir[1], bdir[2]});
        res.zeroRoll = std::atan2(Xb[0] * Z0[0] + Xb[1] * Z0[1] + Xb[2] * Z0[2],
                                  Xb[0] * X0[0] + Xb[1] * X0[1] + Xb[2] * X0[2]) * R2D;
        res.residualDeg = std::sqrt(sse / N) * R2D;
        res.ok = true;
        return res;
    }
} // namespace SiteCalib
