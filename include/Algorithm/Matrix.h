#pragma once
#include <cmath>

// ============================================================
// LinAlg — 3D 线性代数原语（最底座，零几何/坐标系/角度语义）
//
// 只管「数」本身：Vec3 / Mat3 及其加减、点叉积、范数、矩阵积、转置、逆、初等旋转。
// 这是能搬去任何项目的**通用设施**，故命名空间叫 LinAlg（线性代数），不叫 Geometry——
// 几何是线代的一个应用，反过来挂"几何"招牌是错位。角 ↔ 朝向 的几何约定在 Geometry.h
// （同属 LinAlg 命名空间，按主题分文件：本文件管裸矩阵，那个管旋转/角度表示）。
//
// 「左操作数即本类型」的运算（A*B、A*v、A.transpose()/inverse()/determinant()）做成 Mat3
// 成员，让上层把矩阵式写成数学原样：R = rotZ(a) * rotX(b) * rotY(c)；对称的 dot/cross/标量积
// 留作自由函数（挂成员会制造"谁点谁"的假不对称）。
// ============================================================
namespace LinAlg
{
    struct Vec3
    {
        double x, y, z;
    };

    struct Mat3
    {
        double m[3][3];

        // ---- 左操作数即 Mat3 的运算：成员 ----
        [[nodiscard]] Mat3 operator*(const Mat3 &B) const
        {
            return {{{m[0][0] * B.m[0][0] + m[0][1] * B.m[1][0] + m[0][2] * B.m[2][0],
                      m[0][0] * B.m[0][1] + m[0][1] * B.m[1][1] + m[0][2] * B.m[2][1],
                      m[0][0] * B.m[0][2] + m[0][1] * B.m[1][2] + m[0][2] * B.m[2][2]},
                     {m[1][0] * B.m[0][0] + m[1][1] * B.m[1][0] + m[1][2] * B.m[2][0],
                      m[1][0] * B.m[0][1] + m[1][1] * B.m[1][1] + m[1][2] * B.m[2][1],
                      m[1][0] * B.m[0][2] + m[1][1] * B.m[1][2] + m[1][2] * B.m[2][2]},
                     {m[2][0] * B.m[0][0] + m[2][1] * B.m[1][0] + m[2][2] * B.m[2][0],
                      m[2][0] * B.m[0][1] + m[2][1] * B.m[1][1] + m[2][2] * B.m[2][1],
                      m[2][0] * B.m[0][2] + m[2][1] * B.m[1][2] + m[2][2] * B.m[2][2]}}};
        }

        [[nodiscard]] Vec3 operator*(const Vec3 &v) const
        {
            return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
                    m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                    m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
        }

        // 转置（旋转矩阵正交，转置即逆——worldToGimbal 用它拉回云台系）。
        [[nodiscard]] Mat3 transpose() const
        {
            return {{{m[0][0], m[1][0], m[2][0]},
                     {m[0][1], m[1][1], m[2][1]},
                     {m[0][2], m[1][2], m[2][2]}}};
        }

        [[nodiscard]] double determinant() const
        {
            return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
                   m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                   m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        }

        // 逆：先算行列式判奇异（|det|<1e-15 → ok=false、返回零阵哨兵，调用方据 ok 取舍、不得用返回值）；
        // 非奇异才值得算伴随阵（= 余子式转置）。返回阵每项 = 对应代数余子式 / det，一步 brace 成形。
        [[nodiscard]] Mat3 inverse(bool &ok) const
        {
            const double det = determinant();
            ok = std::abs(det) >= 1e-15;
            if (!ok) return {};
            const double s = 1.0 / det;
            return {{{(m[1][1] * m[2][2] - m[1][2] * m[2][1]) * s,
                      (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * s,
                      (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * s},
                     {(m[1][2] * m[2][0] - m[1][0] * m[2][2]) * s,
                      (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * s,
                      (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * s},
                     {(m[1][0] * m[2][1] - m[1][1] * m[2][0]) * s,
                      (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * s,
                      (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * s}}};
        }

        // 单位阵：公开静态常量（取代旧 identity() 函数）。类内只能声明（此处 Mat3 尚不完整），
        // 定义在类外。inline 变量（C++17）允许 header-only 多 TU 单一实体。
        static const Mat3 identity;
    };

    inline const Mat3 Mat3::identity{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};

    // ---- Vec3 代数（左操作数非 Vec3 / 对称运算：自由函数）----
    [[nodiscard]] inline Vec3 operator+(const Vec3 &a, const Vec3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    [[nodiscard]] inline Vec3 operator-(const Vec3 &a, const Vec3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    [[nodiscard]] inline Vec3 operator*(const double s, const Vec3 &v) { return {s * v.x, s * v.y, s * v.z}; }
    [[nodiscard]] inline Vec3 operator*(const Vec3 &v, const double s) { return s * v; }

    [[nodiscard]] inline double dot(const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    [[nodiscard]] inline Vec3 cross(const Vec3 &a, const Vec3 &b)
    {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }
    // 模方 = ‖v‖²（= v·v）：只为「比大小 / 判退化」时用它，省下 norm 的一次 sqrt——
    // 数学上 ‖a‖<‖b‖ ⇔ ‖a‖²<‖b‖²，但 sqrt 吃算力，能不开方就不开方（计算机上的妥协）。
    [[nodiscard]] inline double norm2(const Vec3 &v) { return dot(v, v); }
    // 模长 ‖v‖：真要长度（归一化 / 取夹角弧度）时才用，内部走 norm2 再开方。
    [[nodiscard]] inline double norm(const Vec3 &v) { return std::sqrt(norm2(v)); }

    // 最近旋转（正交极分解的旋转因子）：把"近似/带噪/求和后"的矩阵投影回最接近的正交阵。
    // Higham 迭代 R ← ½(R + R⁻ᵀ) 收敛到 M 的正交极因子。旋转平均 / Wahba 求解都靠它落回 SO(3)。
    // 注：返回阵的 det 可能为 +1(旋转) 或 -1(反射，M 退化时)——调用方用 determinant() 自检。
    [[nodiscard]] inline Mat3 nearestRotation(const Mat3 &M)
    {
        Mat3 R = M;
        for (int it = 0; it < 32; ++it)
        {
            bool ok;
            const Mat3 Rinv = R.inverse(ok);
            if (!ok) break; // M 奇异 → 提前退出，det 自检会判退化
            const Mat3 Rit = Rinv.transpose();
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
} // namespace LinAlg
