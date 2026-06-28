#pragma once
#include <cmath>

// ============================================================
// Matrix — 3D 线性代数原语（最底座，零几何/坐标系/角度语义）
//
// 只管「数」本身：Vec3 / Mat3 及其加减、点叉积、范数、矩阵积、转置、逆、初等旋转。
// 角 ↔ 单位矢量 ↔ 姿态旋转 的几何换算在 Geometry.h（依赖本头）。
// 运算用算符重载，让上层把矩阵式写成数学原样：R = rotZ(a) * rotX(b) * rotY(c)。
// ============================================================
namespace Geometry
{
    struct Vec3
    {
        double x, y, z;
    };

    struct Mat3
    {
        double m[3][3];
    };

    // ---- Vec3 代数 ----
    [[nodiscard]] inline Vec3 operator+(const Vec3 &a, const Vec3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    [[nodiscard]] inline Vec3 operator-(const Vec3 &a, const Vec3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    [[nodiscard]] inline Vec3 operator*(const double s, const Vec3 &v) { return {s * v.x, s * v.y, s * v.z}; }
    [[nodiscard]] inline Vec3 operator*(const Vec3 &v, const double s) { return s * v; }

    [[nodiscard]] inline double dot(const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    [[nodiscard]] inline Vec3 cross(const Vec3 &a, const Vec3 &b)
    {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }
    [[nodiscard]] inline double norm(const Vec3 &v) { return std::sqrt(dot(v, v)); }

    // ---- Mat3 代数 ----
    [[nodiscard]] inline Mat3 operator*(const Mat3 &A, const Mat3 &B)
    {
        Mat3 R{};
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
            {
                double v = 0.0;
                for (int k = 0; k < 3; ++k)
                    v += A.m[r][k] * B.m[k][c];
                R.m[r][c] = v;
            }
        return R;
    }

    [[nodiscard]] inline Vec3 operator*(const Mat3 &A, const Vec3 &v)
    {
        return {A.m[0][0] * v.x + A.m[0][1] * v.y + A.m[0][2] * v.z,
                A.m[1][0] * v.x + A.m[1][1] * v.y + A.m[1][2] * v.z,
                A.m[2][0] * v.x + A.m[2][1] * v.y + A.m[2][2] * v.z};
    }

    // 转置（旋转矩阵正交，转置即逆——worldToGimbal 用它拉回云台系）。
    [[nodiscard]] inline Mat3 transpose(const Mat3 &A)
    {
        Mat3 R{};
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                R.m[r][c] = A.m[c][r];
        return R;
    }

    [[nodiscard]] inline Mat3 identity()
    {
        return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    }

    // 逆（伴随矩阵 / 行列式）；奇异（|det|<1e-15）→ false，inv 不写。
    [[nodiscard]] inline bool inverse(const Mat3 &M, Mat3 &inv)
    {
        Mat3 C; // 余子式（代数余子式）矩阵
        C.m[0][0] =  M.m[1][1] * M.m[2][2] - M.m[1][2] * M.m[2][1];
        C.m[0][1] = -(M.m[1][0] * M.m[2][2] - M.m[1][2] * M.m[2][0]);
        C.m[0][2] =  M.m[1][0] * M.m[2][1] - M.m[1][1] * M.m[2][0];
        C.m[1][0] = -(M.m[0][1] * M.m[2][2] - M.m[0][2] * M.m[2][1]);
        C.m[1][1] =  M.m[0][0] * M.m[2][2] - M.m[0][2] * M.m[2][0];
        C.m[1][2] = -(M.m[0][0] * M.m[2][1] - M.m[0][1] * M.m[2][0]);
        C.m[2][0] =  M.m[0][1] * M.m[1][2] - M.m[0][2] * M.m[1][1];
        C.m[2][1] = -(M.m[0][0] * M.m[1][2] - M.m[0][2] * M.m[1][0]);
        C.m[2][2] =  M.m[0][0] * M.m[1][1] - M.m[0][1] * M.m[1][0];
        const double det = M.m[0][0] * C.m[0][0] + M.m[0][1] * C.m[0][1] + M.m[0][2] * C.m[0][2];
        if (std::abs(det) < 1e-15) return false;
        const double invDet = 1.0 / det;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                inv.m[r][c] = C.m[c][r] * invDet; // 伴随 = 余子式转置
        return true;
    }

    // 初等旋转：绕 +x/+y/+z 轴 CCW（右手系），弧度。拼 Tait-Bryan 欧拉矩阵积的积木。
    [[nodiscard]] inline Mat3 rotX(const double a)
    {
        const double c = std::cos(a), s = std::sin(a);
        return {{{1, 0, 0}, {0, c, -s}, {0, s, c}}};
    }
    [[nodiscard]] inline Mat3 rotY(const double a)
    {
        const double c = std::cos(a), s = std::sin(a);
        return {{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}};
    }
    [[nodiscard]] inline Mat3 rotZ(const double a)
    {
        const double c = std::cos(a), s = std::sin(a);
        return {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
    }
} // namespace Geometry
