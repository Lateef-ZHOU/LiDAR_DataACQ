#pragma once
#include <cmath>

#include "Algorithm/Matrix.h" // Vec3 / Mat3 + 线性代数运算（底座之底座）

// ============================================================
// Geometry.h — 旋转/角度的表示与几何换算（仍属 LinAlg 命名空间）
//
// 同属 LinAlg（与 Matrix.h 按主题分文件：那个管裸矩阵，本文件管"角 ↔ 朝向"的约定）。
// 朝向通货是 Rotation（继承 Mat3 的旋转矩阵本体）：把"欧拉↔朝向 / 复合 / 转方向 / 求逆"这些
// 约定相关的操作收成方法，从而让类型本身就说明"我是个朝向"。ENU(东,北,天)，水平角真北顺时针、
// 垂直角抬头为正。世界系 (方位角,高度角) 与云台系 (水平角 pan,俯仰角 tilt) 公式同构、共用约定。
// 约定只在此定义一次，"究竟用哪个 model"由上层（PTZTask::Gimbal）显式注入，底座不默认。
// ============================================================
namespace LinAlg
{
    // M_PI 换 constexpr，避免宏污染 include 本头的 TU。后续各表用 LinAlg::kPi。
    inline constexpr double kPi = 3.14159265358979323846;

    // 三个角度数（°），**本身不构成一个确定朝向**——故意不叫 EulerAngles：它按上下文身兼三职：
    //   ① 朝向：作 Euler 角时三个数不够，还需「轴序/内外旋/符号」装配约定，约定在 Rotation::fromEuler(·,
    //      GimbalModel) 这个具名边界注入（底座不默认）；
    //   ② 角速度：PTZDirecTask 复用为三轴速率（符号=方向、绝对值=速率），此时与 Euler 无关；
    //   ③ 2-DOF 方向：只用 horizontal/vertical（方位/高度），roll 留 0。
    // 即"三个数 + 语境赋义"，约定的显式性落在操作（Rotation::fromEuler）而非类型名上。
    struct Angles
    {
        double horizontal;
        double vertical;
        double roll = 0.0;
    };

    // 角度回绕到 [0, 360)（通用工具，UI 联动 / 各换算共用，避免各处重抄）。
    [[nodiscard]] inline double Wrap360(double deg)
    {
        deg = std::fmod(deg, 360.0);
        return deg < 0.0 ? deg + 360.0 : deg;
    }

    // 清除 roll（纯算法，零应用语义）：给前向 forward + 参考上向 up，返回「无滚转」上向——
    // 即 up 在 ⟂forward 平面内的单位分量。两次叉积：right = forward×up，noRollUp = right̂×forward
    // （等价于 up 减去其在 forward 上的投影，但叉积式天然给出单位长结果，省一次归一化）。
    // forward 内部归一；forward ∥ up（叉积退化、roll 无从定义）→ 返回 Vec3::Empty()，调用方 if(!up)
    // 取舍、自择参考向量。三维相机 NoRoll 取它写回 ViewUp；中间量 right 不外露（无人需要）。
    [[nodiscard]] inline Vec3 NoRollUp(const Vec3 &forward, const Vec3 &up)
    {
        const double fl = forward.norm();
        if (fl < 1e-12) return Vec3::Empty(); // forward 退化
        const Vec3 f = (1.0 / fl) * forward;

        const Vec3 right = f.cross(up);
        const double rl = right.norm();
        if (rl < 1e-9) return Vec3::Empty();    // forward ∥ up
        return ((1.0 / rl) * right).cross(f);   // right̂×f：已单位（right̂⊥f 且均归一）
    }

    // ── 装配约定目录（GimbalModel）──────────────────────────────────────────────
    // 三个角不足以确定朝向，还需「轴序 / 内外旋 / 符号」这套约定。底座有权知道"有哪些约定"
    // （纯数学目录），但**无权假设用哪个**——调用方（云台知识的持有者，见 PTZTask::Gimbal）必须显式
    // 传入。换一台装配不同的云台 = 增一个枚举值 + 其 detail 数学，下游标定/变换全不动。
    enum class GimbalModel
    {
        Standard ///< 我们这台：内旋 ZXY、方位与翻滚取负向、ENU。
    };

    namespace detail
    {
        [[nodiscard]] inline double clamp1(const double x) { return x < -1.0 ? -1.0 : (x > 1.0 ? 1.0 : x); }

        // —— Standard 模型的「角 ↔ 旋转矩阵」数学（**私有**：只许 Rotation 按 model 分派调用；外部裸用 =
        //    "不带约定的危险变换"，故不出 detail）。R = Rz(-方位)·Rx(俯仰)·Ry(-滚转)，boresight=R 第2列。
        [[nodiscard]] inline Mat3 matFromEulerStandard(const Angles a)
        {
            constexpr double D2R = kPi / 180.0;
            return rotZ(-a.horizontal * D2R) * rotX(a.vertical * D2R) * rotY(-a.roll * D2R);
        }
        // 严格逆：方位=atan2(R01,R11)、俯仰=asin(R21)、滚转=atan2(R20,R22)（无损往返，除万向锁 cos v=0）。
        [[nodiscard]] inline Angles eulerFromMatStandard(const Mat3 &R)
        {
            constexpr double R2D = 180.0 / kPi;
            return {Wrap360(std::atan2(R(0, 1), R(1, 1)) * R2D),
                    std::asin(clamp1(R(2, 1))) * R2D,
                    std::atan2(R(2, 0), R(2, 2)) * R2D};
        }
    } // namespace detail

    // ── Rotation — 朝向本体（旋转矩阵）──────────────────────────────────────────
    // IS-A Mat3（复用全部线代），但语义收窄为 SO(3)，并把"角↔朝向 / 复合 / 转方向 / 求逆"这些
    // **约定相关**的操作收成方法：看到 Rotation 就知道"这是个朝向"，看到 Mat3 就知道"这是个一般矩阵"
    // （如风廓线正规方程的 AᵀA）。约定边界全强制带 GimbalModel，无 model 的裸变换不复存在。
    struct Rotation : Mat3
    {
        Rotation() : Mat3(Mat3::Identity()) {}
        explicit Rotation(const Mat3 &mat) : Mat3(mat) {}

        // 角 → 朝向 / 朝向 → 角：按 model 分派（新增云台在两个 switch 各加一 case + 其 detail 数学）。
        [[nodiscard]] static Rotation fromEuler(const Angles a, const GimbalModel model)
        {
            switch (model) { case GimbalModel::Standard: default: return Rotation(detail::matFromEulerStandard(a)); }
        }
        [[nodiscard]] Angles toEuler(const GimbalModel model) const
        {
            switch (model) { case GimbalModel::Standard: default: return detail::eulerFromMatStandard(*this); }
        }

        [[nodiscard]] Rotation inverse() const { return Rotation(transpose()); } // 正交阵转置即逆
        // 复合保型（左乘）：旋转不可交换，顺序固定。转方向沿用 Mat3::operator*(Vec3)。
        [[nodiscard]] Rotation operator*(const Rotation &o) const { return Rotation(Mat3::operator*(o)); }
        [[nodiscard]] Vec3 operator*(const Vec3 &v) const { return Mat3::operator*(v); }
    };

    // 给「零位标定姿态 pose」+ 一个朝向角，在 pose 关联的两系间换算（整旋转复合，滚转一并携带）：
    //   gimbalToWorld：R_world  = R(pose)·R(gimbal)；worldToGimbal：R_gimbal = R(pose)⁻¹·R(world)。
    // 二者互逆，同样强制带 model（pose 与 gimbal/world 同一约定）。
    [[nodiscard]] inline Angles gimbalToWorld(const Angles pose, const Angles gimbal, const GimbalModel model)
    {
        return (Rotation::fromEuler(pose, model) * Rotation::fromEuler(gimbal, model)).toEuler(model);
    }
    [[nodiscard]] inline Angles worldToGimbal(const Angles pose, const Angles world, const GimbalModel model)
    {
        return (Rotation::fromEuler(pose, model).inverse() * Rotation::fromEuler(world, model)).toEuler(model);
    }
} // namespace LinAlg
