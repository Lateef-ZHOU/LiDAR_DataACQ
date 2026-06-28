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

    // 三角姿态：水平角 / 垂直角 / 翻滚角（°）。底层**无坐标系含义**——只是三个数；究竟是世界系
    // （方位角/高度角）还是云台系（水平角/俯仰角）由上层按字段语境赋义。方向类（无翻滚）留 roll=0。
    struct Angles
    {
        double horizontal;
        double vertical;
        double roll = 0.0;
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
    } // namespace detail

    [[nodiscard]] inline double DirVert(const Vec3 &d) ///< 单位矢量 → 垂直角 [-90,90]（°）
    {
        return std::asin(detail::clamp1(d.z)) * (180.0 / kPi);
    }

    // 无滚转正交基（纯算法，零应用语义）：给定前向 forward 与参考上向 up，构造右手系基
    //   frameUp = up 在 ⟂forward 上的归一分量（Gram-Schmidt）、right = forward × frameUp。
    // forward 内部归一；forward ∥ up（叉积退化）→ 返回 false，right/frameUp 不写，由调用方
    // 自择参考向量。等价于"look-at"相机的无滚转视基，标定与三维相机 NoRoll 共用此原语。
    [[nodiscard]] inline bool OrthonormalFrame(Vec3 forward, const Vec3 &up, Vec3 &right, Vec3 &frameUp)
    {
        const double fn = std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
        if (fn < 1e-12) return false;
        forward = {forward.x / fn, forward.y / fn, forward.z / fn};

        const double d = up.x * forward.x + up.y * forward.y + up.z * forward.z;
        const Vec3 proj{up.x - d * forward.x, up.y - d * forward.y, up.z - d * forward.z};
        const double pn = std::sqrt(proj.x * proj.x + proj.y * proj.y + proj.z * proj.z);
        if (pn < 1e-9) return false;

        frameUp = {proj.x / pn, proj.y / pn, proj.z / pn};
        right = {forward.y * frameUp.z - forward.z * frameUp.y, // right = forward × frameUp
                 forward.z * frameUp.x - forward.x * frameUp.z,
                 forward.x * frameUp.y - forward.y * frameUp.x};
        return true;
    }
} // namespace Geometry
