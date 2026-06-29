#pragma once
#include <cmath>

#include "Algorithm/Matrix.h" // Vec3 / Mat3 + 线性代数运算（底座之底座）

// ============================================================
// Geometry — 几何换算（底座）
//
// 球面角 ↔ 单位矢量 ↔ 姿态旋转；ENU(东,北,天)，水平角真北顺时针、垂直角抬头为正。
// 世界系 (方位角,高度角) 与云台系 (水平角 pan,俯仰角 tilt) 公式同构，共用同一对原语：
//   d = [sin(h)cos(v), cos(h)cos(v), sin(v)]；h = atan2(d.x,d.y)、v = asin(d.z)。
// 纯线性代数（Vec3/Mat3 的乘、转置、逆、初等旋转）下沉到 Matrix.h，本头只管几何语义。
// 风廓线反演 / 站点标定 / 坐标变换都从这里取，约定只在此定义一次。
// ============================================================
namespace Geometry
{
    // M_PI 换 constexpr，避免宏污染 include 本头的 TU。后续各表用 Geometry::kPi。
    inline constexpr double kPi = 3.14159265358979323846;

    // 三个角度数（°），**本身不构成一个确定朝向**——故意不叫 EulerAngles：它按上下文身兼三职：
    //   ① 朝向：作 Euler 角时三个数不够，还需「轴序/内外旋/符号」装配约定，约定在 quatFromEuler(·,
    //      GimbalModel) 这个具名边界注入（底座不默认）；
    //   ② 角速度：PTZDirecTask 复用为三轴速率（符号=方向、绝对值=速率），此时与 Euler 无关；
    //   ③ 2-DOF 方向：只用 horizontal/vertical（方位/高度），roll 留 0。
    // 即"三个数 + 语境赋义"，约定的显式性落在操作（quatFromEuler）而非类型名上。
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

    // 无滚转正交基（纯算法，零应用语义）：给定前向 forward 与参考上向 up，构造右手系基
    //   frameUp = up 在 ⟂forward 上的归一分量（Gram-Schmidt）、right = forward × frameUp。
    // forward 内部归一；forward ∥ up（叉积退化）→ 返回 false，right/frameUp 不写，由调用方
    // 自择参考向量。等价于"look-at"相机的无滚转视基，标定与三维相机 NoRoll 共用此原语。
    [[nodiscard]] inline bool OrthonormalFrame(Vec3 forward, const Vec3 &up, Vec3 &right, Vec3 &frameUp)
    {
        const double fn = norm(forward);
        if (fn < 1e-12)
            return false;
        forward = (1.0 / fn) * forward;

        const Vec3 proj = up - dot(up, forward) * forward; // up ⟂forward 分量（Gram-Schmidt）
        const double pn = norm(proj);
        if (pn < 1e-9)
            return false;

        frameUp = (1.0 / pn) * proj;
        right = cross(forward, frameUp);
        return true;
    }
    // 姿态三元组 → 旋转矩阵 R：Tait-Bryan 欧拉序——方位(绕世界上向)→俯仰→滚转(绕 boresight)。
    // ENU + 方位真北顺时针 + boresight=机体 Y(前向) 的约定 ⇒ R = Rz(-方位)·Rx(俯仰)·Ry(-滚转)；三者全 0 → I。
    // 纯几何，无坐标系语义。boresight 即 R 第 2 列。
    [[nodiscard]] inline Mat3 rotationFromAngles(const Angles a)
    {
        constexpr double D2R = kPi / 180.0;
        return rotZ(-a.horizontal * D2R) * rotX(a.vertical * D2R) * rotY(-a.roll * D2R);
    }

    // rotationFromAngles 的严格逆：直接从 R 的元素读回三元组（无需中转 Vec3）。
    //   boresight = R 第 2 列 → 方位=atan2(R01,R11)、俯仰=asin(R21)；滚转=atan2(R20,R22)（藏在 R 别处）。
    // 三轴无损往返：anglesFromRotation(rotationFromAngles(a)) == a（除万向锁奇异 cos v=0）。
    [[nodiscard]] inline Angles anglesFromRotation(const Mat3 &R)
    {
        constexpr double R2D = 180.0 / kPi;
        return {Wrap360(std::atan2(R.m[0][1], R.m[1][1]) * R2D), // 方位
                std::asin(std::clamp(R.m[2][1], -1.0, 1.0)) * R2D,      // 俯仰
                std::atan2(R.m[2][0], R.m[2][2]) * R2D};         // 滚转
    }

    // ── 欧拉角 ↔ 四元数（**唯一需要"装配约定"的边界**）──────────────────────────────
    // 三个角不足以确定朝向，还需「轴序 / 内外旋 / 符号」这套约定。底座有权知道"有哪些约定"
    // （纯数学目录），但**无权假设用哪个**——调用方（云台知识的持有者，见 PTZTask）必须显式传入
    // GimbalModel。换一台装配不同的云台 = 在此扩一个枚举值 + 其数学，下游标定/变换全不动。
    enum class GimbalModel
    {
        Standard ///< 我们这台：内旋 ZXY、方位与翻滚取负向、ENU；即 rotationFromAngles 的约定。
    };

    [[nodiscard]] inline Quat quatFromEuler(const Angles a, const GimbalModel model)
    {
        switch (model)
        {
        case GimbalModel::Standard:
        default:
            return quatFromMat(rotationFromAngles(a));
        }
    }

    [[nodiscard]] inline Angles eulerFromQuat(const Quat &q, const GimbalModel model)
    {
        switch (model)
        {
        case GimbalModel::Standard:
        default:
            return anglesFromRotation(matFromQuat(q));
        }
    }

    // 给「零位标定姿态 pose」+ 一个朝向角，在 pose 关联的两个系之间换算。
    // 三轴完整版：朝向也升格为整旋转 R(·)，按旋转复合（左乘）传递，滚转一并携带——
    //   gimbalToWorld：R_world  = R(pose)·R(gimbal)
    //   worldToGimbal：R_gimbal = R(pose)ᵀ·R(world)
    // 二者互逆。应用层把这对读作 世界系 ↔ 云台系：pose 即站点标定零位三元组。
    // 注：旋转不可交换，顺序固定（后一旋转作用在前一旋转已转过的坐标系里）。

    // 云台系 → 世界系。
    [[nodiscard]] inline Angles gimbalToWorld(const Angles pose, const Angles gimbal)
    {
        return anglesFromRotation(rotationFromAngles(pose) * rotationFromAngles(gimbal));
    }

    // 世界系 → 云台系。
    [[nodiscard]] inline Angles worldToGimbal(const Angles pose, const Angles world)
    {
        return anglesFromRotation(transpose(rotationFromAngles(pose)) * rotationFromAngles(world));
    }
} // namespace Geometry
