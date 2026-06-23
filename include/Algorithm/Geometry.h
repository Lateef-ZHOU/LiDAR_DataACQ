#pragma once
#include <cmath>

// ============================================================
// Geometry — 几何原语（底座）
//
// 球面角 ↔ 单位矢量；ENU(东,北,天)，水平角真北顺时针、垂直角抬头为正。
// 世界系 (方位角,高度角) 与云台系 (水平角 pan,俯仰角 tilt) 公式同构，共用同一对原语：
//   d = [sin(h)cos(v), cos(h)cos(v), sin(v)]；h = atan2(d.x,d.y)、v = asin(d.z)。
// 风廓线反演 / 站点标定 / 坐标变换都从这里取，约定只在此定义一次。
// ============================================================
namespace Geometry
{
    // M_PI 换 constexpr，避免宏污染 include 本头的 TU。后续各表用 Geometry::kPi。
    inline constexpr double kPi = 3.14159265358979323846;

    struct Vec3
    {
        double x, y, z;
    };

    struct Mat3
    {
        double m[3][3];
    };

    [[nodiscard]] inline Vec3 UnitDir(const double horizDeg, const double vertDeg) ///< 球面角 → 单位矢量
    {
        constexpr double D2R = kPi / 180.0;
        const double h = horizDeg * D2R, v = vertDeg * D2R, cv = std::cos(v);
        return {std::sin(h) * cv, std::cos(h) * cv, std::sin(v)};
    }

    // 角度回绕到 [0, 360)（通用工具，UI 联动 / 各换算共用，避免各处重抄）。
    [[nodiscard]] inline double Wrap360(double deg)
    {
        deg = std::fmod(deg, 360.0);
        return deg < 0.0 ? deg + 360.0 : deg;
    }

    [[nodiscard]] inline double DirHoriz(const Vec3 &d) ///< 单位矢量 → 水平角 [0,360)（°）
    {
        return Wrap360(std::atan2(d.x, d.y) * (180.0 / kPi));
    }

    namespace detail
    {
        [[nodiscard]] inline double clamp1(const double x) { return x < -1.0 ? -1.0 : (x > 1.0 ? 1.0 : x); }

        // no-roll 基：给定 boresight b（单位向量），取与世界上方最接近的"无翻滚"右(X0)/上(Z0)基，
        // 满足 (X0, b, Z0) 右手系。供"零位姿态三元组 ↔ R"的正反换算（站点标定 + 坐标变换）共用，
        // 确保两侧翻滚定义一致。boresight 近竖直时（gimbal-lock）退化为以世界北做参考。
        inline void noRollBasis(const double b[3], double X0[3], double Z0[3])
        {
            const double dotUp = b[2]; // up·b, up=[0,0,1]
            double z[3] = {-dotUp * b[0], -dotUp * b[1], 1.0 - dotUp * b[2]};
            double zn = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
            if (zn < 1e-9)
            {
                const double dotN = b[1]; // north·b, north=[0,1,0]
                z[0] = -dotN * b[0]; z[1] = 1.0 - dotN * b[1]; z[2] = -dotN * b[2];
                zn = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
            }
            Z0[0] = z[0] / zn; Z0[1] = z[1] / zn; Z0[2] = z[2] / zn;
            X0[0] = b[1] * Z0[2] - b[2] * Z0[1]; // X0 = b × Z0
            X0[1] = b[2] * Z0[0] - b[0] * Z0[2];
            X0[2] = b[0] * Z0[1] - b[1] * Z0[0];
        }
    } // namespace detail

    [[nodiscard]] inline double DirVert(const Vec3 &d) ///< 单位矢量 → 垂直角 [-90,90]（°）
    {
        return std::asin(detail::clamp1(d.z)) * (180.0 / kPi);
    }
} // namespace Geometry
