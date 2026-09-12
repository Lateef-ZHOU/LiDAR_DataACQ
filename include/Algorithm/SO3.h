#pragma once
#include <algorithm>
#include <array>
#include <concepts>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "Algorithm/Matrix.h" // LinAlg::Vec3 / Mat3 + 线性代数底座

// ════════════════════════════════════════════════════════════
// 【单位契约】全工程角量：**跨边界一律「角度(°)」，弧度只活在 SO(3) 内核**
//
//   · canonical = 角度：凡跨边界 / 被存储 / 被传递的角量——Actuation、规格里的 world、规格参数、
//     Joint 作动范围、WorldModel 三轴范围、落盘文件、UI 显示——全部是「度」。为什么选度而非弧度：
//     UI / 文件 / 电机协议(SerialProtocol)三个外边界天生是度，只有最内核的 trig/exp 需要弧度；选度 → 换算
//     只发生在内核门口一处，且内存里存的值人能读。
//   · 弧度 = SO(3) 内核的实现细节，**绝不外逃**：仅 expmap / logRotation 及局部 trig 吃/吐弧度，
//     它们在自己首/末行换算（`D2R`=deg→rad 进门、`R2D`=rad→deg 出门）。`D2R`/`R2D`/`DEG_TO_RAD`
//     就是全工程的「弧度前沿」——grep 它们即可看全部弧度触点（现仅 SO3::toOrientation/intrinsicXYZ、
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
//
// 声明与定义分开：类内只留声明 + 一行式平凡成员，复杂 inline 定义集中在类外（仍 header-only，单文件）。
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

    // ── SO(3) 流形工具（手眼标定 / 装配模型用；复杂实现见类外）──
    [[nodiscard]] static LinAlg::Mat3 expmap(const LinAlg::Vec3 &rotvec);   // 指数映射（Rodrigues，弧度）
    [[nodiscard]] static LinAlg::Mat3 nearestRotation(const LinAlg::Mat3 &M); // 最近旋转（Higham 极分解）
    [[nodiscard]] static LinAlg::Vec3 logRotation(const LinAlg::Mat3 &R);     // 旋转对数（SO(3)→so(3)，弧度）

private:
    // 裸包装:仅供已知正交的内部路径(exp/fromApprox/operator*/inverse)用，不对外——外部进不来非正交阵。
    explicit SO3(const LinAlg::Mat3 &m) : LinAlg::Mat3(m) {}
};

// ── SO3 inline 实现（类外，header-only）────────────────────────
// 指数映射（Rodrigues，logRotation 的逆）：旋转向量 axis·angle（弧度）→ 旋转矩阵。PoE 正向的积木。
//   R = cosθ·I + sinθ·[û]× + (1−cosθ)·ûûᵀ，θ=‖rotvec‖。近零 → 单位阵。
inline LinAlg::Mat3 SO3::expmap(const LinAlg::Vec3 &rotvec)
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
inline LinAlg::Mat3 SO3::nearestRotation(const LinAlg::Mat3 &M)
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

// 旋转对数（SO(3) → so(3)）：axis·angle 向量（弧度）。角 0 → 零向量；角近 π 轴向不可靠。
inline LinAlg::Vec3 SO3::logRotation(const LinAlg::Mat3 &R)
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

// ============================================================
// Joint — 一根关节：带符号单位轴向（IS-A LinAlg::Vec3）+ 作动范围 [min,max]（°）
//
// 把"轴向"和"这根轴能转多少"绑在一起：轴向继续当 Vec3 用（PoE 连乘按基类切片，正向不变），
// 额外持作动限位 min_/max_。角度命令的环形归一（wrap → [0,360)）与范围判定（contains，含浮点
// 容差）都在此收口——"这根轴够不够得着"是关节自己的知识，上层不得另设硬编码限位。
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

    // 作动值落在 [min,max] 内（带极小容差吸收反解链路的浮点噪声）。
    [[nodiscard]] bool contains(const double deg) const { return deg >= min_ - kEps && deg <= max_ + kEps; }

private:
    static constexpr double kEps = 1e-6; // 浮点噪声容差（trig/矩阵链路的舍入）
    double min_ = 0.0;
    double max_ = 360.0;
};

// ============================================================
// GimbalModel — 装配模型（关节列表）：作动量 ↔ 朝向
//
// 定朝向需「轴序 / 内外旋 / 符号」约定——本质是把每根关节的（带符号）单位轴向按复合顺序排成一串。
// 关节列表**就是模型的核心数据**，轴数即表长、不写死；每个 Joint 自带作动范围。指数积(PoE)/旋量：
//     R(θ₁,…,θ_N) = ∏ exp(θ_i[û_i]×)   （内旋=动轴=正序连乘）
//
// 正向 toOrientation 通用且简单，收在基类。**反向 toAngles = 真逆运动学**，通用解复杂度极高、可能
// 多解/无解（见 [[project_gimbal_inverse_kinematics]]），故**做成纯虚 → 基类抽象，每个具体模型自写
// 简单闭式**：正交轴子类(WorldModel/PanTiltModel)复用 protected intrinsicXYZ 提取；将来非正交轴子类
// 另写 Paden–Kahan。**无 fromJoints**——一袋任意关节没有已知反解，不能是可实例化模型。
//
// **关节表由继承 `std::vector<Joint>` 改为私有持有**（2026-09-12）。原判是"关节列表就是模型的核心
// 数据，故 IS-A"，改它的不是审美是一条编译错误：设备自本日起**继承**自己的装配模型（见
// GMBDevice），于是 `SqafDevice` 也就 IS-A 一个 vector——而 Qt 的 `QMetaType::fromType<SqafDevice>`
// 会探测"此型别可否相等比较"，它顺着基类找到了 `std::vector::operator==`、认定可行、再实例化，
// 然后在 `std::equal` 里硬错：`Joint` 没有 `operator==`。**这是典型的 SFINAE 逃逸**——探测看得见
// 声明、看不见体，一旦承诺就无从退回。
// 顺带关掉的还有那扇更显眼的门：设备一旦 IS-A vector，任何拿着 `GMBDeviceBase&` 的人都能对一台
// **正在跑**的云台 `clear()` / `push_back()` / `resize()`，而清空关节表会让 `orthoBasis()` 去读空表
// 的第 0 个元素。私有继承本可封门，但本仓库判过私有继承禁用；改私有持有一举两清。
// 代价：要自己开两扇**只读**门（axisCount / axis）——UI 的角度输入框确实要拿世界系那两根
// 轴的作动范围当上下限。但**写入面全没了**，而这次要堵的恰恰就是写入面与那个惹事的 operator==。
//
// 「两个模型间换算」（世界↔云台）**不做成成员**——它是两台 model + 一个基座位姿的关系，不属于任一模型；
// 就是几行 SO3 复合（`frame.toOrientation` / `inverse` / `toAngles`），在唯一用它的 RunPlan 里就地写。
// ============================================================
class GimbalModel
{
public:
    virtual ~GimbalModel() = default;

    // 轴数 / 第 i 根关节（**只读**）：关节表改私有持有后留的两扇读口。外部真有客户——UI 的角度
    // 输入框拿世界系那两根轴的作动范围当上下限（见 RUNDock）。写入口一概不开：关节表是构造期就定下的事实。
    [[nodiscard]] std::size_t axisCount() const noexcept { return joints_.size(); }
    [[nodiscard]] const Joint &axis(const std::size_t i) const { return joints_[i]; }

    // 作动量 → 朝向（PoE 正向，通用）：R = ∏ exp(θ_i·û_i)，θ_i = act 前 N 分量（act 短于轴数则余轴不作动）。
    [[nodiscard]] SO3 toOrientation(const Actuation &act) const;
    // 朝向 → 作动量（反向 = 逆运动学）：**纯虚，各具体模型自写简单闭式**（正交轴走 intrinsicXYZ）。
    // 反解落在关节作动范围外（如 pan-tilt 够不着的负俯仰）→ nullopt——"够不够得着"是模型职责，
    // 上层拿到 nullopt 即拒绝，不得自设硬编码限位复查。
    [[nodiscard]] virtual std::optional<Actuation> toAngles(const SO3 &R) const = 0;

protected:
    explicit GimbalModel(std::vector<Joint> joints) : joints_(std::move(joints)) {}

    // 范围收口（供各子类 toAngles 末行收尾）：逐轴过 Joint::contains，任一越界即 nullopt。
    [[nodiscard]] std::optional<Actuation> checkRange(Actuation act) const
    {
        for (std::size_t i = 0; i < joints_.size() && i < act.size(); ++i)
            if (!joints_[i].contains(act[i]))
                return std::nullopt;
        return act;
    }

    // 正交轴通用提取（供各正交轴子类 toAngles 复用，非正交轴子类不用它）：把关节轴补成正交 U∈SO(3)
    //（缺的第 3 列 = 前两轴叉积），E=UᵀRU 还原标准内旋 XYZ，返回 {θ₁,θ₂,θ₃}(°)。子类按自身轴数截断即作动量。
    [[nodiscard]] std::array<double, 3> intrinsicXYZ(const SO3 &R) const;

private:
    // 把关节轴补成正交 3×3：第 3 列缺则用前两轴叉积补(双轴→û₁×û₂)。要求各轴正交、N≥2(任何 pan-tilt 皆是)。
    [[nodiscard]] LinAlg::Mat3 orthoBasis() const;

    // 关节表 [主]：轴向 + 作动范围，按复合顺序排列。**私有持有**（见类注：从前是公开继承）。
    std::vector<Joint> joints_;
};

// ── GimbalModel inline 实现（类外，header-only）─────────────────
inline SO3 GimbalModel::toOrientation(const Actuation &act) const
{
    constexpr double D2R = SO3::kPi / 180.0;
    SO3 R; // 单位
    for (std::size_t i = 0; i < joints_.size() && i < act.size(); ++i)
        R = R * SO3::exp(act[i] * D2R * joints_[i]); // 逐轴轴角指数(各保证正交)再复合
    return R;
}

inline std::array<double, 3> GimbalModel::intrinsicXYZ(const SO3 &R) const
{
    const LinAlg::Mat3 U = orthoBasis();
    const LinAlg::Mat3 E = U.transpose() * R * U;
    constexpr double R2D = 180.0 / SO3::kPi;
    const double e02 = E(0, 2) < -1.0 ? -1.0 : (E(0, 2) > 1.0 ? 1.0 : E(0, 2));
    return {SO3::Wrap360(std::atan2(-E(1, 2), E(2, 2)) * R2D), // θ₁
            std::asin(e02) * R2D,                              // θ₂
            std::atan2(-E(0, 1), E(0, 0)) * R2D};              // θ₃
}

inline LinAlg::Mat3 GimbalModel::orthoBasis() const
{
    const LinAlg::Vec3 a0 = joints_[0];
    const LinAlg::Vec3 a1 = joints_[1];
    const LinAlg::Vec3 a2 = joints_.size() > 2 ? LinAlg::Vec3(joints_[2]) : LinAlg::Vec3::cross(a0, a1);
    return {a0.x(), a1.x(), a2.x(),
            a0.y(), a1.y(), a2.y(),
            a0.z(), a1.z(), a2.z()};
}

// ── GimbalModelLike：**装配模型的钉扣**（与契约同住，形制同 HandleLike / GMBCollectorLike）。
// 两条要求：是 GimbalModel 的后代（PoE 正向 + 自写闭式反解都在那条链上），且**无参可造**——
// 范围自 2026-09-12 起是图册的基本域而非设备行程，模型遂不带任何 per-device 参数，这才使得
// "设备继承自己的装配模型"成立（继承来的基类子对象由默认构造就位，无从传参）。
template <typename M>
concept GimbalModelLike = std::derived_from<M, GimbalModel> && std::default_initializable<M>;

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

    [[nodiscard]] std::optional<Actuation> toAngles(const SO3 &R) const override
    {
        const auto e = intrinsicXYZ(R);
        return checkRange({e[0], e[1], e[2]}); // az, el, roll（三轴范围覆盖 intrinsicXYZ 值域，实际恒有值）
    }
};

// ============================================================
// PanTiltModel — 双轴 pan(绕 -ẑ) + tilt(绕 x̂)，内旋，ENU。R = Rz(-pan)·Rx(tilt)。
//
// 轴向/符号是「pan-tilt」的定义，固定写死。**作动范围也固定写死**（2026-09-12 用户裁定，从
// ctor 参数改为常量）——因为这两对数在这里**不是设备行程，是图册的基本域**：
//
//   · 若容许 tilt 越过 ±90°，则 `(pan, tilt)` → 指向是 **2 对 1** 的：
//     `(pan, tilt)` 与 `(pan+180°, 180°−tilt)` 指向完全相同，只差 180° 的翻滚。
//     实测：(30°,30°) 与 (210°,150°) 都给出 az=30° el=30°，翻滚分别是 0° 与 −180°。
//   · 而**本模型不表达翻滚**。注意是"不关心"而非"固定为某值"——两者不是一回事：前者说任意值
//     皆可，后者说只能是那个值。既然不关心，模型手里就没有任何东西能把那两个作动量分开。
//   · 于是容许 tilt>90° 等于往定义域里塞一对模型自己分不清的点。把 tilt 收进 [0°,90°]
//     （上半球）之后，`(pan,tilt)` 与指向一一对应，图册才是图册。
//
// **反解本来就是规范单值的**，这一改不是为了修它：`intrinsicXYZ` 的 θ₂ 出自 asin ⇒ 恒在
// [−90°,90°]，θ₁ 出自 atan2+Wrap360 ⇒ 恒在 [0°,360°)。喂 (210°,150°) 正解再反解，拿回来的是
// (30°,30°)——**单值,且已经是规范代表元**。二义性只在**正解**那一侧，即有人直接拿越界作动量
// 去驱动。收窄定义域就是把那条路堵上。
//
// **设备的真实行程不在这儿了**（代价明码）：它住在真正执行钳位的地方——MCZT 是
// `McztVocab::TiltAngle2Code` 的 [−2°,+92°]（发给电机的最后一道闸），sqaf 是 UI 校验器读的
// `SqafConfig`。sqaf 的宪法本就写着 0/360/0/90，逐字相同；MCZT 那 ±2° 的余量从此对**建表**
// 不可见——规划够不到 el<0°，而测风从不向下看，没有损失。
//
// 反解 = 良定的 2-DOF 指向：正交双轴走 intrinsicXYZ，取前两分量 {pan, tilt}（第三分量 roll 双轴
// 产生不出，丢弃即投到可达指向；基座真倾斜时这一丢是已知近似，见
// [[project_gimbal_inverse_kinematics]]）。
// ============================================================
class PanTiltModel : public GimbalModel
{
public:
    // 无参：见类注——这两对数是图册的基本域，不是哪台设备的行程，故没有可填的余地。
    PanTiltModel()
        : GimbalModel({{{0.0, 0.0, -1.0}, 0.0, 360.0}, // pan：环形一周
                       {{1.0, 0.0, 0.0}, 0.0, 90.0}})  // tilt：上半球，收在 ±90 内保住单值
    {
    }

    [[nodiscard]] std::optional<Actuation> toAngles(const SO3 &R) const override
    {
        const auto e = intrinsicXYZ(R);
        return checkRange({e[0], e[1]}); // pan, tilt（落到上半球之外——如负俯仰——即 nullopt）
    }
};
