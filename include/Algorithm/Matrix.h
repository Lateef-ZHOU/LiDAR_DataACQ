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

    // 单位四元数 (w + xi + yj + zk)：朝向的紧凑无歧义表示。与 Mat3 互转见下方 quatFromMat/matFromQuat。
    struct Quat
    {
        double w, x, y, z;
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

    [[nodiscard]] inline double determinant(const Mat3 &M)
    {
        return M.m[0][0] * (M.m[1][1] * M.m[2][2] - M.m[1][2] * M.m[2][1]) -
               M.m[0][1] * (M.m[1][0] * M.m[2][2] - M.m[1][2] * M.m[2][0]) +
               M.m[0][2] * (M.m[1][0] * M.m[2][1] - M.m[1][1] * M.m[2][0]);
    }

    // 最近旋转（正交极分解的旋转因子）：把"近似/带噪/求和后"的矩阵投影回最接近的正交阵。
    // Higham 迭代 R ← ½(R + R⁻ᵀ) 收敛到 M 的正交极因子。旋转平均 / Wahba 求解都靠它落回 SO(3)。
    // 注：返回阵的 det 可能为 +1(旋转) 或 -1(反射，M 退化时)——调用方用 determinant 自检。
    [[nodiscard]] inline Mat3 nearestRotation(const Mat3 &M)
    {
        Mat3 R = M;
        for (int it = 0; it < 32; ++it)
        {
            Mat3 Rinv;
            if (!inverse(R, Rinv)) break; // M 奇异 → 提前退出，det 自检会判退化
            const Mat3 Rit = transpose(Rinv);
            double diff = 0.0;
            Mat3 next;
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                {
                    next.m[r][c] = 0.5 * (R.m[r][c] + Rit.m[r][c]);
                    diff += std::abs(next.m[r][c] - R.m[r][c]);
                }
            R = next;
            if (diff < 1e-12) break;
        }
        return R;
    }

    // 旋转对数（SO(3) → so(3) 的向量形式）：返回 axis·angle 的旋转向量。
    //   angle = acos((trace−1)/2)；轴 ∝ R 的反对称部分 (R21−R12, R02−R20, R10−R01) = 2·sinθ·n。
    // 角 0 → 零向量；角接近 π 时反对称部分趋零、轴向不可靠（调用方避免用接近 180° 的相对旋转）。
    [[nodiscard]] inline Vec3 logRotation(const Mat3 &R)
    {
        double cosA = (R.m[0][0] + R.m[1][1] + R.m[2][2] - 1.0) * 0.5;
        cosA = cosA < -1.0 ? -1.0 : (cosA > 1.0 ? 1.0 : cosA);
        const double angle = std::acos(cosA);
        const Vec3 w{R.m[2][1] - R.m[1][2], R.m[0][2] - R.m[2][0], R.m[1][0] - R.m[0][1]};
        const double s = norm(w);
        if (s < 1e-12) return {0.0, 0.0, 0.0}; // 近单位 → 零旋转
        return (angle / s) * w;                // = angle · 单位轴
    }

    // 旋转矩阵 → 单位四元数（Shepperd，按最大对角元择分支保数值稳定）。纯数学，约定无关。
    [[nodiscard]] inline Quat quatFromMat(const Mat3 &R)
    {
        const double t = R.m[0][0] + R.m[1][1] + R.m[2][2];
        Quat q;
        if (t > 0.0)
        {
            const double s = std::sqrt(t + 1.0) * 2.0; // s = 4w
            q.w = 0.25 * s;
            q.x = (R.m[2][1] - R.m[1][2]) / s;
            q.y = (R.m[0][2] - R.m[2][0]) / s;
            q.z = (R.m[1][0] - R.m[0][1]) / s;
        }
        else if (R.m[0][0] > R.m[1][1] && R.m[0][0] > R.m[2][2])
        {
            const double s = std::sqrt(1.0 + R.m[0][0] - R.m[1][1] - R.m[2][2]) * 2.0; // 4x
            q.w = (R.m[2][1] - R.m[1][2]) / s;
            q.x = 0.25 * s;
            q.y = (R.m[0][1] + R.m[1][0]) / s;
            q.z = (R.m[0][2] + R.m[2][0]) / s;
        }
        else if (R.m[1][1] > R.m[2][2])
        {
            const double s = std::sqrt(1.0 + R.m[1][1] - R.m[0][0] - R.m[2][2]) * 2.0; // 4y
            q.w = (R.m[0][2] - R.m[2][0]) / s;
            q.x = (R.m[0][1] + R.m[1][0]) / s;
            q.y = 0.25 * s;
            q.z = (R.m[1][2] + R.m[2][1]) / s;
        }
        else
        {
            const double s = std::sqrt(1.0 + R.m[2][2] - R.m[0][0] - R.m[1][1]) * 2.0; // 4z
            q.w = (R.m[1][0] - R.m[0][1]) / s;
            q.x = (R.m[0][2] + R.m[2][0]) / s;
            q.y = (R.m[1][2] + R.m[2][1]) / s;
            q.z = 0.25 * s;
        }
        return q;
    }

    // 单位四元数 → 旋转矩阵。纯数学，约定无关（输入应已归一）。
    [[nodiscard]] inline Mat3 matFromQuat(const Quat &q)
    {
        const double w = q.w, x = q.x, y = q.y, z = q.z;
        return {{{1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - w * z), 2.0 * (x * z + w * y)},
                 {2.0 * (x * y + w * z), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - w * x)},
                 {2.0 * (x * z - w * y), 2.0 * (y * z + w * x), 1.0 - 2.0 * (x * x + y * y)}}};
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
