#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "Algorithm/Matrix.h" // LinAlg::Vec3 / Mat3 + 线性代数底座

// ════════════════════════════════════════════════════════════
// 【单位契约】全工程角量：**跨边界一律「角度(°)」，弧度只活在 SO(3) 内核**
//
//   · canonical = 角度：凡跨边界 / 被存储 / 被传递的角量——Actuation、ProcessTask::dir、Task 参数、
//     Joint 作动范围、WorldModel 三轴范围、落盘文件、UI 显示——全部是「度」。为什么选度而非弧度：
//     UI / 文件 / 电机协议(PelcoD)三个外边界天生是度，只有最内核的 trig/exp 需要弧度；选度 → 换算
//     只发生在内核门口一处，且内存里存的值人能读。
//   · 弧度 = SO(3) 内核的实现细节，**绝不外逃**：仅 expmap / logRotation 及局部 trig 吃/吐弧度，
//     它们在自己首/末行换算（`D2R`=deg→rad 进门、`R2D`=rad→deg 出门）。`D2R`/`R2D`/`DEG_TO_RAD`
//     就是全工程的「弧度前沿」——grep 它们即可看全部弧度触点（现仅 SO3::toOrientation/toAngles、
//     WindProfile、WindBarbPlottable、SiteCalibration 输出处，各是一次门口换算，无泄漏）。
//   · 铁律：任何函数若需弧度，就地换、就地用、就地换回，**不得把弧度写进 Actuation 或跨模块传递**。
// ════════════════════════════════════════════════════════════

// 作动量：一台 model 各轴的作动值（°），按关节位置对位，长度 = 轴数。原 SO3::Angles{h,v,roll} 三槽
// 即此——它本就是「世界系这台三轴虚拟云台」的作动量（见 WorldModel）。世界角 / 云台角 / 角速度都是它，
// 区别只在「哪台 model」。（作动方向 / 速率语义另有一套理论，暂复用本别名占位，日后再分。）
using Actuation = std::vector<double>;

// ============================================================
// SO3 — 朝向对象（继承 LinAlg::Mat3，本体即 SO(3) 群元素 = 旋转矩阵）+ 通用几何工具门面
//
// 线代是通用设施（LinAlg），旋转是其应用，独立成类、脱离 LinAlg。SO3 本体 IS-A 旋转矩阵
// （朝向矩阵即内部状态），把"复合 / 求逆"做成方法；Wrap360 / SO(3) 流形工具
// （expmap / nearestRotation / logRotation）作静态方法。**"作动量↔朝向"的换算不在这里——它依赖装配，
// 交给 GimbalModel**（见下，本类只管"朝向本身"，与具体装配无关）。ENU：方位真北顺时针、高度抬头为正。
// ============================================================
class SO3 : public LinAlg::Mat3
{
public:
    static constexpr double kPi = 3.14159265358979323846;

    SO3() : LinAlg::Mat3(LinAlg::Mat3::Identity()) {} // 单位朝向

    // 构造只走「保证正交」的路:轴角指数映射 / 把近似阵投影回最近旋转 / 拷贝既有 SO3。**不开放裸
    // Mat3 构造**——随手给个 Mat3 未必正交,而 inverse()=转置、各种复合都依赖"本体恒正交"这条不变量
    // (否则转置≠逆、复合脱离 SO(3))。裸 Mat3→SO3 仅作私有,供已知正交的内部复合包装(见末尾)。
    [[nodiscard]] static SO3 exp(const LinAlg::Vec3 &rotvec) { return SO3(expmap(rotvec)); }       // 轴角(旋量/四元数同源)→旋转
    [[nodiscard]] static SO3 fromApprox(const LinAlg::Mat3 &m) { return SO3(nearestRotation(m)); } // 近似/带噪阵→最近旋转(Higham)

    [[nodiscard]] SO3 inverse() const { return SO3(transpose()); } // 本体恒正交 → 转置即逆
    // 复合保型（左乘）：旋转不可交换，顺序固定。转方向沿用基类 Mat3::operator*(Vec3)。
    [[nodiscard]] SO3 operator*(const SO3 &o) const { return SO3(LinAlg::Mat3::operator*(o)); }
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
    explicit SO3(const LinAlg::Mat3 &m) : LinAlg::Mat3(m) {}
};

// ============================================================
// Joint — 一根关节：带符号单位轴向（IS-A LinAlg::Vec3）+ 作动范围 [min,max]（°）
//
// 把"轴向"和"这根轴能转多少"绑在一起：轴向继续当 Vec3 用（PoE 连乘按基类切片，正向不变），
// 额外持作动限位 min_/max_。角度命令的环形归一在此收口（wrap → [0,360)）；如何据 [min,max]
// 做校验 / 夹取暂留给上层——先把基础设施搭好。
// ============================================================
class Joint : public LinAlg::Vec3
{
public:
    // 轴向 + 作动范围 [lo,hi]（°）。非 explicit：便于 GimbalModel 列表构造 {{x,y,z},lo,hi}。
    Joint(const LinAlg::Vec3 &axis, const double lo, const double hi)
        : LinAlg::Vec3(axis), min_(lo), max_(hi) {}

    [[nodiscard]] double min() const { return min_; }
    [[nodiscard]] double max() const { return max_; }

    // 命令角环形归一到 [0,360)。
    [[nodiscard]] double wrap(const double deg) const { return SO3::Wrap360(deg); }

private:
    double min_ = 0.0;
    double max_ = 360.0;
};

// ============================================================
// GimbalModel — 装配模型（关节列表）及"作动量 ↔ 朝向"换算
//
// 定朝向需「轴序 / 内外旋 / 符号」约定——本质是把每根关节的（带符号）单位轴向按复合顺序排成一串。
// 关节列表**就是模型的核心数据**，故 GimbalModel **IS-A** `std::vector<Joint>`（继承而非持有，轴数即
// size()，不写死；每个 Joint 自带作动范围）。指数积(PoE)/旋量：
//     R(θ₁,…,θ_N) = ∏ exp(θ_i[û_i]×)   （内旋=动轴=正序连乘）
// 符号塌缩进轴向、轴序进列序。作动量 `Actuation`（每轴一个）依次喂前 N 根轴。
//
// 正向 toOrientation 用 PoE(逐轴连乘,任意 N)，通用且简单，收在基类。**反向 toAngles = 真逆运动学**，
// 通用解复杂度极高、可能多解/无解（见 [[project_gimbal_inverse_kinematics]]），故**做成纯虚 → 基类抽象，
// 每个具体模型自写简单闭式**：正交轴子类(WorldModel/PanTiltModel)复用 protected intrinsicXYZ 提取；
// 将来非正交轴子类另写 Paden–Kahan。**无 fromJoints**——一袋任意关节没有已知反解，不能是可实例化模型。
// ============================================================
class GimbalModel : public std::vector<Joint>
{
public:
    virtual ~GimbalModel() = default;

    // 作动量 → 朝向（PoE 正向，通用）：R = ∏ exp(θ_i·û_i)，θ_i = act 前 N 分量（act 短于轴数则余轴不作动）。
    [[nodiscard]] SO3 toOrientation(const Actuation &act) const
    {
        constexpr double D2R = SO3::kPi / 180.0;
        SO3 R; // 单位
        for (std::size_t i = 0; i < size() && i < act.size(); ++i)
            R = R * SO3::exp(act[i] * D2R * (*this)[i]); // 逐轴轴角指数(各保证正交)再复合
        return R;
    }
    // 朝向 → 作动量（反向 = 逆运动学）：**纯虚，各具体模型自写简单闭式**（正交轴走 intrinsicXYZ）。
    [[nodiscard]] virtual Actuation toAngles(const SO3 &R) const = 0;

    // 在「pose 所在 frame 模型」与本模型间换算（pose/world 是 frame 的作动量，gimbal 是本模型的作动量）：
    //   gimbalToWorld：R_world = R_pose·R_gimbal，回到 frame 作动量；
    //   worldToGimbal：R_gimbal = R_pose⁻¹·R_world，落到本模型作动量。互逆。（toAngles 虚分派到各自模型）
    [[nodiscard]] Actuation gimbalToWorld(const GimbalModel &frame, const Actuation &pose, const Actuation &gimbal) const
    {
        return frame.toAngles(frame.toOrientation(pose) * toOrientation(gimbal));
    }
    [[nodiscard]] Actuation worldToGimbal(const GimbalModel &frame, const Actuation &pose, const Actuation &world) const
    {
        return toAngles(frame.toOrientation(pose).inverse() * frame.toOrientation(world));
    }

protected:
    explicit GimbalModel(std::vector<Joint> joints) : std::vector<Joint>(std::move(joints)) {}

    // 正交轴通用提取（供各正交轴子类 toAngles 复用，非正交轴子类不用它）：把关节轴补成正交 U∈SO(3)
    //（缺的第 3 列 = 前两轴叉积），E=UᵀRU 还原标准内旋 XYZ，返回 {θ₁,θ₂,θ₃}(°)。子类按自身轴数截断即作动量。
    [[nodiscard]] std::array<double, 3> intrinsicXYZ(const SO3 &R) const
    {
        const LinAlg::Mat3 U = orthoBasis();
        const LinAlg::Mat3 E = U.transpose() * R * U;
        constexpr double R2D = 180.0 / SO3::kPi;
        const double e02 = E(0, 2) < -1.0 ? -1.0 : (E(0, 2) > 1.0 ? 1.0 : E(0, 2));
        return {SO3::Wrap360(std::atan2(-E(1, 2), E(2, 2)) * R2D), // θ₁
                std::asin(e02) * R2D,                              // θ₂
                std::atan2(-E(0, 1), E(0, 0)) * R2D};              // θ₃
    }

private:
    // 把关节轴补成正交 3×3：第 3 列缺则用前两轴叉积补(双轴→û₁×û₂)。要求各轴正交、N≥2(任何 pan-tilt 皆是)。
    [[nodiscard]] LinAlg::Mat3 orthoBasis() const
    {
        const LinAlg::Vec3 a0 = (*this)[0];
        const LinAlg::Vec3 a1 = (*this)[1];
        const LinAlg::Vec3 a2 = size() > 2 ? LinAlg::Vec3((*this)[2]) : LinAlg::Vec3::cross(a0, a1);
        return {a0.x(), a1.x(), a2.x(),
                a0.y(), a1.y(), a2.y(),
                a0.z(), a1.z(), a2.z()};
    }
};

// ============================================================
// WorldModel — 世界系 ENU，本质是一台「三正交轴、内旋」的虚拟云台
//
// 关键洞见：世界系不是独立概念，它就是个 GimbalModel——az/el/roll 即这台三轴虚拟云台的作动量。
// 三轴取 û₁=-ẑ(方位,真北顺时针)、û₂=x̂(高度,抬头为正)、û₃=û₁×û₂=-ŷ(翻滚)，正是 orthoBasis 补出的正交基。
// 反解：三正交轴直接 XYZ 提取，返回 {az, el, roll} 三作动量。
// ============================================================
class WorldModel : public GimbalModel
{
public:
    WorldModel() : GimbalModel({{{0.0, 0.0, -1.0}, 0.0, 360.0},     // az 方位
                                {{1.0, 0.0, 0.0}, -90.0, 90.0},     // el 高度
                                {{0.0, -1.0, 0.0}, -180.0, 180.0}}) // roll 翻滚
    {
    }

    [[nodiscard]] Actuation toAngles(const SO3 &R) const override
    {
        const auto e = intrinsicXYZ(R);
        return {e[0], e[1], e[2]}; // az, el, roll
    }
};

// ============================================================
// PanTiltModel — 我们这台物理云台：双轴 pan(绕 -ẑ) + tilt(绕 x̂)，内旋，ENU。R = Rz(-pan)·Rx(tilt)。
//
// 轴向/符号是「pan-tilt」的定义，固定写死；作动范围随设备，由 ctor 传入（换同构云台改范围即可）。
// 反解 = 良定的 2-DOF 指向：正交双轴走 intrinsicXYZ，取前两分量 {pan, tilt}（第三分量 roll 双轴产生不出，
// 丢弃即投到可达指向；基座真倾斜时这一丢是已知近似，见 [[project_gimbal_inverse_kinematics]]）。
// ============================================================
class PanTiltModel : public GimbalModel
{
public:
    PanTiltModel(const double panMin, const double panMax, const double tiltMin, const double tiltMax)
        : GimbalModel({{{0.0, 0.0, -1.0}, panMin, panMax},   // pan
                       {{1.0, 0.0, 0.0}, tiltMin, tiltMax}}) // tilt
    {
    }

    [[nodiscard]] Actuation toAngles(const SO3 &R) const override
    {
        const auto e = intrinsicXYZ(R);
        return {e[0], e[1]}; // pan, tilt
    }
};
