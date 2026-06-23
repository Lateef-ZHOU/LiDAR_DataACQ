#pragma once
#include <cmath>

#include "Algorithm/Geometry.h"

// ============================================================
// GimbalTransform — 世界系 ↔ 云台系 坐标变换
//
// 消费站点标定（零位方位角/高度角/翻滚角，即云台零位时 boresight 的世界姿态）建出
// 基座→世界旋转 R，把"真实想指的世界系方位角/高度角"与"云台水平角/俯仰角指令"互相换算。
// 约定与 SiteCalib / WindProfile 完全一致：ENU(东,北,天)；方位角(真北顺时针,°)、高度角(°)；
// 水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正；d_B=[sin pan·cos tilt, cos pan·cos tilt,
// sin tilt]，d_W=R·d_B、d_B=Rᵀ·d_W。
//
// 单次换算自带一次 BaseToWorldRotation 没必要；调用方（如 RunPlan）应先建一次 R，再对多个
// 目标复用 WorldToGimbal / GimbalToWorld。
// ============================================================
namespace GimbalTransform
{
    struct GimbalAngles
    {
        double pan;  ///< 云台系水平角（°）
        double tilt; ///< 云台系俯仰角（°）
    };

    struct WorldDir
    {
        double azimuth;   ///< 世界系方位角（°，真北顺时针）
        double elevation; ///< 世界系高度角（°）
    };

    // 由"云台零位姿态三元组"(零位方位角/高度角/翻滚角，°) 建 base→world 旋转 R：
    // R 第二列 = boresight 世界指向(方位角,高度角)，再绕 boresight 翻滚。三者全 0 → R=I。
    [[nodiscard]] inline Geometry::Mat3
    BaseToWorldRotation(const double zeroAzimuth, const double zeroElevation, const double zeroRoll)
    {
        using Geometry::detail::noRollBasis;
        const double phi = zeroRoll * (Geometry::kPi / 180.0);

        const Geometry::Vec3 bv = Geometry::UnitDir(zeroAzimuth, zeroElevation);
        const double b[3] = {bv.x, bv.y, bv.z};

        double X0[3], Z0[3];
        noRollBasis(b, X0, Z0);
        const double c = std::cos(phi), s = std::sin(phi);

        Geometry::Mat3 R{};
        for (int r = 0; r < 3; ++r)
        {
            R.m[r][0] = c * X0[r] + s * Z0[r];
            R.m[r][1] = b[r];
            R.m[r][2] = -s * X0[r] + c * Z0[r];
        }
        return R;
    }

    // 世界系 → 云台系：把"真实想指的方位角/高度角"换算成云台水平角/俯仰角指令（d_B = Rᵀ·d_W）。
    [[nodiscard]] inline GimbalAngles
    WorldToGimbal(const Geometry::Mat3 &R, const double azimuth, const double elevation)
    {
        const Geometry::Vec3 d = Geometry::UnitDir(azimuth, elevation);
        const Geometry::Vec3 b{R.m[0][0] * d.x + R.m[1][0] * d.y + R.m[2][0] * d.z,
                               R.m[0][1] * d.x + R.m[1][1] * d.y + R.m[2][1] * d.z,
                               R.m[0][2] * d.x + R.m[1][2] * d.y + R.m[2][2] * d.z};
        return {Geometry::DirHoriz(b), Geometry::DirVert(b)};
    }

    // 云台系 → 世界系：把云台水平角/俯仰角反算成真实方位角/高度角（d_W = R·d_B）。
    [[nodiscard]] inline WorldDir
    GimbalToWorld(const Geometry::Mat3 &R, const double pan, const double tilt)
    {
        const Geometry::Vec3 d = Geometry::UnitDir(pan, tilt);
        const Geometry::Vec3 w{R.m[0][0] * d.x + R.m[0][1] * d.y + R.m[0][2] * d.z,
                               R.m[1][0] * d.x + R.m[1][1] * d.y + R.m[1][2] * d.z,
                               R.m[2][0] * d.x + R.m[2][1] * d.y + R.m[2][2] * d.z};
        return {Geometry::DirHoriz(w), Geometry::DirVert(w)};
    }
} // namespace GimbalTransform
