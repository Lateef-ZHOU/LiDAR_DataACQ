#pragma once
#include <cmath>
#include <utility>
#include <vector>

#include "Algorithm/Matrix.h" // LinAlg::Vec3 / Mat3 + 线性代数底座

// ============================================================
// Geometry — 朝向对象（继承 LinAlg::Mat3）+ 通用几何工具门面
//
// 线代是通用设施（LinAlg），几何是其应用，独立成类、脱离 LinAlg。Geometry 本体 IS-A 旋转矩阵
// （朝向矩阵即内部状态），把"复合 / 求逆"做成方法；Angles 嵌套；Wrap360 / SO(3) 流形工具
// （expmap / nearestRotation / logRotation）作静态方法。**"角↔朝向"的换算不在这里——它依赖云台装配，
// 交给 GimbalModel**（见下，本类只管"朝向本身"，与具体装配无关）。ENU：水平角真北顺时针、垂直角抬头为正。
// ============================================================
class Geometry : public LinAlg::Mat3
{
public:
    static constexpr double kPi = 3.14159265358979323846;

    // 三个角度数（°），**本身不构成确定朝向**——故意不叫 EulerAngles，按上下文身兼三职：朝向 Euler
    //（需 GimbalModel 才定向）/ 角速度（PTZDirecTask 复用）/ 2-DOF 方向（只用 horizontal/vertical）。
    struct Angles
    {
        double horizontal;
        double vertical;
        double roll = 0.0;
    };

    Geometry() : LinAlg::Mat3(LinAlg::Mat3::Identity()) {} // 单位朝向

    // 构造只走「保证正交」的路:轴角指数映射 / 把近似阵投影回最近旋转 / 拷贝既有 Geometry。**不开放裸
    // Mat3 构造**——随手给个 Mat3 未必正交,而 inverse()=转置、各种复合都依赖"本体恒正交"这条不变量
    // (否则转置≠逆、复合脱离 SO(3))。裸 Mat3→Geometry 仅作私有,供已知正交的内部复合包装(见末尾)。
    [[nodiscard]] static Geometry exp(const LinAlg::Vec3 &rotvec) { return Geometry(expmap(rotvec)); }       // 轴角(旋量/四元数同源)→旋转
    [[nodiscard]] static Geometry fromApprox(const LinAlg::Mat3 &m) { return Geometry(nearestRotation(m)); } // 近似/带噪阵→最近旋转(Higham)

    [[nodiscard]] Geometry inverse() const { return Geometry(transpose()); } // 本体恒正交 → 转置即逆
    // 复合保型（左乘）：旋转不可交换，顺序固定。转方向沿用基类 Mat3::operator*(Vec3)。
    [[nodiscard]] Geometry operator*(const Geometry &o) const { return Geometry(LinAlg::Mat3::operator*(o)); }
    [[nodiscard]] LinAlg::Vec3 operator*(const LinAlg::Vec3 &v) const { return LinAlg::Mat3::operator*(v); }

    // 角度回绕到 [0, 360)（通用工具，UI 联动 / 各换算共用）。
    [[nodiscard]] static double Wrap360(double deg)
    {
        deg = std::fmod(deg, 360.0);
        return deg < 0.0 ? deg + 360.0 : deg;
    }

    // ── SO(3) 流形工具（手眼标定 / 装配模型用）──
    // 指数映射（Rodrigues，logRotation 的逆）：旋转向量 axis·angle → 旋转矩阵。PoE 正向的积木。
    //   R = cosθ·I + sinθ·[û]× + (1−cosθ)·ûûᵀ，θ=‖rotvec‖。近零 → 单位阵。
    [[nodiscard]] static LinAlg::Mat3 expmap(const LinAlg::Vec3 &rotvec)
    {
        const double th = rotvec.norm();
        if (th < 1e-12) return LinAlg::Mat3::Identity();
        const LinAlg::Vec3 u = (1.0 / th) * rotvec;
        const double c = std::cos(th), s = std::sin(th), k = 1.0 - c;
        const double x = u.x(), y = u.y(), z = u.z();
        return {c + k * x * x, k * x * y - s * z, k * x * z + s * y,
                k * y * x + s * z, c + k * y * y, k * y * z - s * x,
                k * z * x - s * y, k * z * y + s * x, c + k * z * z};
    }
    // 最近旋转（Higham 正交极分解）：把带噪/求和后的矩阵投影回最近正交阵。det 可能 ±1，调用方自检。
    [[nodiscard]] static LinAlg::Mat3 nearestRotation(const LinAlg::Mat3 &M)
    {
        LinAlg::Mat3 R = M;
        for (int it = 0; it < 32; ++it)
        {
            const LinAlg::Mat3 Rinv = R.inverse();
            if (!Rinv)
                break; // M 奇异 → 提前退出，det 自检会判退化
            const LinAlg::Mat3 Rit = Rinv.transpose();
            double diff = 0.0;
            LinAlg::Mat3 next;
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                {
                    next(r, c) = 0.5 * (R(r, c) + Rit(r, c));
                    diff += std::abs(next(r, c) - R(r, c));
                }
            R = next;
            if (diff < 1e-12)
                break;
        }
        return R;
    }
    // 旋转对数（SO(3) → so(3)）：axis·angle 向量。角 0 → 零向量；角近 π 轴向不可靠。
    [[nodiscard]] static LinAlg::Vec3 logRotation(const LinAlg::Mat3 &R)
    {
        double cosA = (R(0, 0) + R(1, 1) + R(2, 2) - 1.0) * 0.5;
        cosA = cosA < -1.0 ? -1.0 : (cosA > 1.0 ? 1.0 : cosA);
        const double angle = std::acos(cosA);
        const LinAlg::Vec3 w{R(2, 1) - R(1, 2), R(0, 2) - R(2, 0), R(1, 0) - R(0, 1)};
        const double s = w.norm();
        if (s < 1e-12)
            return LinAlg::Vec3::Zeros(); // 近单位 → 零旋转
        return (angle / s) * w;           // = angle · 单位轴
    }

private:
    // 裸包装:仅供已知正交的内部路径(exp/fromApprox/operator*/inverse)用，不对外——外部进不来非正交阵。
    explicit Geometry(const LinAlg::Mat3 &m) : LinAlg::Mat3(m) {}
};

// ============================================================
// GimbalModel — 云台装配模型（关节轴列表）及"角 ↔ 朝向"换算
//
// 定朝向需「轴序 / 内外旋 / 符号」约定——本质是把每根关节轴的（带符号）单位向量按复合顺序排成一串
// (**`Vec3` 列表,轴数即列表长度,不写死**;我们这台恰好双轴 pan+tilt,但结构不假设)。指数积(PoE)/旋量：
//     R(θ₁,…,θ_N) = ∏ exp(θ_i[û_i]×)   （内旋=动轴=正序连乘）
// 符号塌缩进轴向、轴序进列序。`Angles` 三槽 (horizontal/vertical/roll) 依次喂前 N 根轴(故 N≤3)。
//
// 正向 toOrientation 用 PoE(逐轴连乘,任意 N);反向 toAngles 把轴补成正交 U∈SO(3)(缺的列叉积补),
// `E=UᵀRU` 还原标准内旋 XYZ 再提取——超出轴数的角分量自然≈0(双轴时 roll≈0)。要求各轴正交(常见云台皆是)。
// ============================================================
class GimbalModel
{
public:
    // 我们这台 Standard：双轴。pan 绕 -ẑ（方位真北顺时针为正）、tilt 绕 x̂（抬头为正）、ENU。即 R=Rz(-az)·Rx(el)。
    [[nodiscard]] static GimbalModel Standard() { return GimbalModel({{0.0, 0.0, -1.0}, {1.0, 0.0, 0.0}}); }
    // 通用：给一串（带符号单位）关节轴，按复合顺序。轴数 = 列表长度（≤3，因 Angles 三槽）。
    [[nodiscard]] static GimbalModel fromAxes(std::vector<LinAlg::Vec3> axes) { return GimbalModel(std::move(axes)); }

    // 角 → 朝向（PoE 正向）：R = ∏ exp(θ_i·û_i)，θ_i 取 Angles 三槽前 N 个。
    [[nodiscard]] Geometry toOrientation(const Geometry::Angles a) const
    {
        const double angs[3] = {a.horizontal, a.vertical, a.roll};
        constexpr double D2R = Geometry::kPi / 180.0;
        Geometry R; // 单位
        for (std::size_t i = 0; i < axes_.size() && i < 3; ++i)
            R = R * Geometry::exp(angs[i] * D2R * axes_[i]); // 逐轴轴角指数(各保证正交)再复合
        return R;
    }
    // 朝向 → 角（反向）：补成正交 U∈SO(3)，E=UᵀRU 还原标准内旋 XYZ 再提取；超出轴数的分量自然≈0。
    [[nodiscard]] Geometry::Angles toAngles(const Geometry &R) const
    {
        const LinAlg::Mat3 U = orthoBasis();
        const LinAlg::Mat3 E = U.transpose() * R * U;
        constexpr double R2D = 180.0 / Geometry::kPi;
        const double e02 = E(0, 2) < -1.0 ? -1.0 : (E(0, 2) > 1.0 ? 1.0 : E(0, 2));
        return {Geometry::Wrap360(std::atan2(-E(1, 2), E(2, 2)) * R2D), // θ₁ horizontal
                std::asin(e02) * R2D,                                   // θ₂ vertical
                std::atan2(-E(0, 1), E(0, 0)) * R2D};                   // θ₃ roll(轴数<3 时≈0)
    }

    // 给「零位姿态 pose」+ 一个朝向角，在 pose 关联两系间换算：
    //   gimbalToWorld：R_world = R(pose)·R(gimbal)；worldToGimbal：R_gimbal = R(pose)⁻¹·R(world)。互逆。
    [[nodiscard]] Geometry::Angles gimbalToWorld(const Geometry::Angles pose, const Geometry::Angles gimbal) const
    {
        return toAngles(toOrientation(pose) * toOrientation(gimbal));
    }
    [[nodiscard]] Geometry::Angles worldToGimbal(const Geometry::Angles pose, const Geometry::Angles world) const
    {
        return toAngles(toOrientation(pose).inverse() * toOrientation(world));
    }

private:
    explicit GimbalModel(std::vector<LinAlg::Vec3> axes) : axes_(std::move(axes)) {}

    // 把关节轴补成正交 3×3：第 3 列缺则用前两轴叉积补(双轴→û₁×û₂)。要求各轴正交、N≥2(任何 pan-tilt 皆是)。
    [[nodiscard]] LinAlg::Mat3 orthoBasis() const
    {
        const LinAlg::Vec3 a0 = axes_[0];
        const LinAlg::Vec3 a1 = axes_[1];
        const LinAlg::Vec3 a2 = axes_.size() > 2 ? axes_[2] : LinAlg::Vec3::cross(a0, a1);
        return {a0.x(), a1.x(), a2.x(),
                a0.y(), a1.y(), a2.y(),
                a0.z(), a1.z(), a2.z()};
    }

    std::vector<LinAlg::Vec3> axes_; ///< 关节轴(带符号单位向量,复合顺序);轴数=size(),≤3
};
