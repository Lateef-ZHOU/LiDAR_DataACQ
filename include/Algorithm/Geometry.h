#pragma once
#include <cmath>

#include "Algorithm/Matrix.h" // LinAlg::Vec3 / Mat3 + 线性代数底座

// ============================================================
// Geometry — 朝向对象 + 几何换算门面（class，收编旋转层全部）
//
// 不再挂在 LinAlg 命名空间下：线代是通用设施（LinAlg），几何是其一种应用，独立成一个 class。
// Geometry 本体 IS-A 旋转矩阵（继承 LinAlg::Mat3，朝向矩阵即其内部状态），把"角↔朝向 / 复合 /
// 求逆"做成方法；Angles / GimbalModel 嵌套其中；Wrap360 / NoRollUp / gimbalToWorld / SO(3) 工具作
// 静态方法收编于此——旋转层的一切从这个类取。约定显式（GimbalModel 必传，见 PTZTask::Gimbal）。
// ENU(东,北,天)：水平角真北顺时针、垂直角抬头为正。
// ============================================================
class Geometry : public LinAlg::Mat3
{
public:
    // 角度 π（曾是 LinAlg::kPi，随旋转层迁入本类）。
    static constexpr double kPi = 3.14159265358979323846;

    // 三个角度数（°），**本身不构成确定朝向**——故意不叫 EulerAngles，按上下文身兼三职：
    //   ① 朝向 Euler（作 Euler 时三数不够，还需 GimbalModel 才定向，见 fromEuler）；
    //   ② 角速度（PTZDirecTask 复用为三轴速率，与 Euler 无关）；③ 2-DOF 方向（只用 horizontal/vertical）。
    struct Angles
    {
        double horizontal;
        double vertical;
        double roll = 0.0;
    };

    // 装配约定目录：底座有权知道"有哪些约定"（纯数学），但**无权假设用哪个**——调用方（云台知识持有者，
    // 见 PTZTask::Gimbal）必须显式传入。换台云台 = 增枚举值 + 其 detail 数学，下游不动。
    enum class GimbalModel
    {
        Standard ///< 我们这台：内旋 ZXY、方位与翻滚取负向、ENU。
    };

    Geometry() : LinAlg::Mat3(LinAlg::Mat3::Identity()) {}
    explicit Geometry(const LinAlg::Mat3 &m) : LinAlg::Mat3(m) {}

    // 角 ↔ 朝向（约定边界全强制带 GimbalModel；按 model 分派，新增云台各加一 case + detail 数学）。
    [[nodiscard]] static Geometry fromEuler(const Angles a, const GimbalModel model)
    {
        switch (model) { case GimbalModel::Standard: default: return Geometry(matFromEulerStandard(a)); }
    }
    [[nodiscard]] Angles toEuler(const GimbalModel model) const
    {
        switch (model) { case GimbalModel::Standard: default: return eulerFromMatStandard(*this); }
    }

    [[nodiscard]] Geometry inverse() const { return Geometry(transpose()); } // 正交阵转置即逆
    // 复合保型（左乘）：旋转不可交换，顺序固定。转方向沿用基类 Mat3::operator*(Vec3)。
    [[nodiscard]] Geometry operator*(const Geometry &o) const { return Geometry(LinAlg::Mat3::operator*(o)); }
    [[nodiscard]] LinAlg::Vec3 operator*(const LinAlg::Vec3 &v) const { return LinAlg::Mat3::operator*(v); }

    // 给「零位姿态 pose」+ 一个朝向角，在 pose 关联两系间换算（整旋转复合，滚转一并携带）：
    //   gimbalToWorld：R_world  = R(pose)·R(gimbal)；worldToGimbal：R_gimbal = R(pose)⁻¹·R(world)。互逆。
    [[nodiscard]] static Angles gimbalToWorld(const Angles pose, const Angles gimbal, const GimbalModel model)
    {
        return (fromEuler(pose, model) * fromEuler(gimbal, model)).toEuler(model);
    }
    [[nodiscard]] static Angles worldToGimbal(const Angles pose, const Angles world, const GimbalModel model)
    {
        return (fromEuler(pose, model).inverse() * fromEuler(world, model)).toEuler(model);
    }

    // 角度回绕到 [0, 360)（通用工具，UI 联动 / 各换算共用）。
    [[nodiscard]] static double Wrap360(double deg)
    {
        deg = std::fmod(deg, 360.0);
        return deg < 0.0 ? deg + 360.0 : deg;
    }

    // 清除 roll（纯算法）：给前向 forward + 参考上向 up，两次叉积得「无滚转」上向——right = forward×up，
    // noRollUp = right̂×forward。forward∥up（退化、roll 无从定义）→ 返回 Vec3::Empty()，调用方 if(!up) 取舍。
    [[nodiscard]] static LinAlg::Vec3 NoRollUp(const LinAlg::Vec3 &forward, const LinAlg::Vec3 &up)
    {
        const double fl = forward.norm();
        if (fl < 1e-12) return LinAlg::Vec3::Empty();
        const LinAlg::Vec3 f = (1.0 / fl) * forward;

        const LinAlg::Vec3 right = f.cross(up);
        const double rl = right.norm();
        if (rl < 1e-9) return LinAlg::Vec3::Empty();
        return ((1.0 / rl) * right).cross(f);
    }

    // ── SO(3) 流形工具（手眼标定专用，"知道矩阵是旋转"，唯一消费者 SiteCalibration）──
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
    [[nodiscard]] static double clamp1(const double x) { return x < -1.0 ? -1.0 : (x > 1.0 ? 1.0 : x); }

    // Standard 模型「角 ↔ 旋转矩阵」数学（私有：只许 fromEuler/toEuler 按 model 分派调用）。
    // R = Rz(-方位)·Rx(俯仰)·Ry(-滚转)，boresight = R 第 2 列。
    [[nodiscard]] static LinAlg::Mat3 matFromEulerStandard(const Angles a)
    {
        constexpr double D2R = kPi / 180.0;
        return LinAlg::rotZ(-a.horizontal * D2R) * LinAlg::rotX(a.vertical * D2R) * LinAlg::rotY(-a.roll * D2R);
    }
    // 严格逆：方位=atan2(R01,R11)、俯仰=asin(R21)、滚转=atan2(R20,R22)（无损往返，除万向锁 cos v=0）。
    [[nodiscard]] static Angles eulerFromMatStandard(const LinAlg::Mat3 &R)
    {
        constexpr double R2D = 180.0 / kPi;
        return {Wrap360(std::atan2(R(0, 1), R(1, 1)) * R2D),
                std::asin(clamp1(R(2, 1))) * R2D,
                std::atan2(R(2, 0), R(2, 2)) * R2D};
    }
};
