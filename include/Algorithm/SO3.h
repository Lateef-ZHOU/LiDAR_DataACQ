#pragma once
#include <algorithm>
#include <array>
#include <memory>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "Algorithm/Matrix.h" // LinAlg::Vec3 / Mat3 + 线性代数底座

// ════════════════════════════════════════════════════════════
// 【单位契约】全工程角量：**跨边界一律「角度(°)」，弧度只活在 SO(3) 内核**
//
//   · canonical = 角度：凡跨边界 / 被存储 / 被传递的角量——各模型的关节当前值、规格参数、
//     Joint 作动范围、WorldModel 三轴范围、落盘文件、UI 显示——全部是「度」。为什么选度而非弧度：
//     UI / 文件 / 电机协议(SerialProtocol)三个外边界天生是度，只有最内核的 trig/exp 需要弧度；选度 → 换算
//     只发生在内核门口一处，且内存里存的值人能读。
//   · 弧度 = SO(3) 内核的实现细节，**绝不外逃**：仅 expmap / logRotation 及局部 trig 吃/吐弧度，
//     它们在自己首/末行换算（`D2R`=deg→rad 进门、`R2D`=rad→deg 出门）。`D2R`/`R2D`/`DEG_TO_RAD`
//     就是全工程的「弧度前沿」——grep 它们即可看全部弧度触点（现仅 SO3::toOrientation/intrinsicXYZ、
//     WindProfile、WindBarbPlottable、SiteCalibration 输出处，各是一次门口换算，无泄漏）。
//   · 铁律：任何函数若需弧度，就地换、就地用、就地换回，**不得把弧度写进关节值或跨模块传递**。
// ════════════════════════════════════════════════════════════

// （**`Actuation` 别名已退役，2026-09-12**：它曾是「一台 model 各轴作动值」的通用词汇，而
//  "哪台 model"恰恰不在它身上——世界角、云台角、角速度同是一只 `vector<double>`，传反了编译器
//  一声不吭。如今**模型实例自己就是位姿**，参考系由类型说（`WorldModel` / `PanTiltModel`），
//  这个别名遂只剩"一袋 double"这一层意思，而那层意思 `std::vector<double>` 自己说得更清楚。
//  仍收一袋 double 的只剩一处内部口 `GimbalModel::moveTo`——云台斗的 `measured()` /
//  `target()` 于 2026-09-13 改交 `PanTiltModel`。）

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
// Joint — 一根关节：带符号单位轴向（IS-A LinAlg::Vec3）+ 作动范围 [min,max] + **当前作动值**（°）
//
// 把"轴向"、"这根轴能转多少"、"它此刻转到哪"绑在一起：轴向继续当 Vec3 用（PoE 连乘按基类切片，
// 正向不变）。范围判定（contains，含浮点容差）在此收口——"这根轴够不够得着"是关节自己的知识，
// 上层不得另设硬编码限位。
//
// **当前值 value_ 是 2026-09-12 加的**，那一步把 `Actuation`（一只裸 `vector<double>`）的存在
// 理由抽掉了：从前一台模型是一张只读的描述表，作动量另装在一只袋子里满世界传，于是"这袋数是
// 谁的、长度对不对"无人知晓。如今**模型实例就是一个位姿**——`WorldModel` 的实例是一个世界朝向，
// `PanTiltModel` 的实例是这台云台的一个位形——参考系由类型说，长度由构造口保证。
// ============================================================
class Joint : public LinAlg::Vec3
{
public:
    // 轴向 + 作动范围 [lo,hi]（°）。非 explicit：便于 GimbalModel 列表构造 {{x,y,z},lo,hi}。
    Joint(const LinAlg::Vec3 &axis, const double lo, const double hi)
        : LinAlg::Vec3(axis), min_(lo), max_(hi) {}

    [[nodiscard]] double min() const { return min_; }
    [[nodiscard]] double max() const { return max_; }
    // 本轴此刻的作动值（°）。出生态 = 0，即"归零位"，是一个**真实且合法**的位形，不是哨兵。
    [[nodiscard]] double value() const { return value_; }

    // 命令角环形归一到 [0,360)。
    [[nodiscard]] double wrap(const double deg) const { return SO3::Wrap360(deg); }

    // 作动值落在 [min,max] 内（带极小容差吸收反解链路的浮点噪声）。
    [[nodiscard]] bool contains(const double deg) const { return deg >= min_ - kEps && deg <= max_ + kEps; }

    // 摆到这个值；越界即拒（返 false，本轴不动）。
    // **外人实际上调不到它**：拿到关节的唯一途径是 `GimbalModel::axis()`，而那口返 const&，
    // 非 const 成员无从调起。靠 const 而不靠 friend（本仓 friend 已全栈归零）——位形的合法性
    // 是**整台**模型的不变量，逐轴乱写会摆出半只位姿，故对外只开整台那一口。
    bool moveTo(const double deg)
    {
        if (!contains(deg))
            return false;
        value_ = deg;
        return true;
    }

private:
    static constexpr double kEps = 1e-6; // 浮点噪声容差（trig/矩阵链路的舍入）
    double min_ = 0.0;
    double max_ = 360.0;
    double value_ = 0.0;
};

// ============================================================
// GimbalModel — 一台云台的**一个位姿**（关节列表，每根关节自带当前值）：位形 ↔ 朝向
//
// 定朝向需「轴序 / 内外旋 / 符号」约定——本质是把每根关节的（带符号）单位轴向按复合顺序排成一串。
// 关节列表**就是模型的核心数据**，轴数即表长、不写死；每个 Joint 自带作动范围。指数积(PoE)/旋量：
//     R(θ₁,…,θ_N) = ∏ exp(θ_i[û_i]×)   （内旋=动轴=正序连乘）
//
// 正向 toOrientation 通用且简单，收在基类。**反向 toAngles = 真逆运动学**，通用解复杂度极高、可能
// 多解/无解（见 [[project_gimbal_inverse_kinematics]]），故**做成纯虚 → 基类抽象，每个具体模型自写
// 简单闭式**：WorldModel 复用 protected intrinsicXYZ 提取，PanTiltModel 在 protected jointBasis 上自写双支闭式；将来非正交轴子类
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

    // 轴数 / 第 i 根关节（**只读**）：关节表改私有持有后留的两扇读口。外部真有客户——UI 的角度
    // 输入框拿世界系那两根轴的作动范围当上下限（原 RUNDock；编排 UI 已删，任务页重建时再接）。写入口一概不开：关节表是构造期就定下的事实。
    [[nodiscard]] std::size_t axisCount() const noexcept { return joints_.size(); }
    [[nodiscard]] const Joint &axis(const std::size_t i) const { return joints_[i]; }

    // **本位姿**的朝向（PoE 正向，通用）：R = ∏ exp(θ_i·û_i)，θ_i 取自各关节自己的当前值。
    // **无参**（2026-09-12）：从前要递一只 `Actuation`，现在位形就在自己身上。于是"同一台模型
    // 求值于两个作动量"这种写法自然消失——两个位姿就是两个对象：
    //     mounting.toOrientation().inverse() * worldTarget.toOrientation()
    [[nodiscard]] SO3 toOrientation() const;

    // ── 反解（朝向 → 一台摆到那个位形的模型）**不在本类声明**，由各具体模型提供一个静态
    //    具名口：`static std::optional<Self> fromOrientation(const SO3 &R)`，空 = 够不着。
    //    （曾有一个 `GimbalModelLike` 钉扣去钉它，2026-09-13 随云台族的模型模板口一并删除——
    //     钉扣唯一的客户就是那个模板口，而那个口在为一台还没遇到的非 pan-tilt 云台预留。）
    //
    // **为什么是静态而不是虚**（2026-09-12 由虚口改）：它要**返自身的具体型**，而协变返回不认
    // 值、也不认 optional；做成虚口就只能返基类指针，调用方再 `static_cast` 下行一次——那次转型
    // 恒真却写在每个调用点上，还白搭一次堆分配。而**三个调用点全都静态知道自己是哪型**
    // （族模板层的 moveTo、标定页、几何核对脚本），没有一个真走擦除。一道零客户的虚派发，
    // 换回来的是每次反解一次 make_unique 加一次下行转型——不划算，遂整口改静态。
    // 副作用是好的：本类没有虚函数了，位姿是被到处按值造的东西，省下的是每个实例一个 vptr。

protected:
    explicit GimbalModel(std::vector<Joint> joints) : joints_(std::move(joints)) {}
    // **非虚 + protected**：反解改静态之后本类一个虚函数都没有了，而位姿从不经基类指针删除
    // （它们是被按值造、按值传的东西）。protected 顺带封死 `delete (GimbalModel *)p`——同
    // Collector / GMBDeviceBase 的判例。
    ~GimbalModel() = default;

    // 摆到这组作动量（供各子类的具名构造口与 solvedFrom 末行收尾）。
    // **要么整台摆成，要么一根不动**：先逐轴验范围，全过了才写——半摆成的位姿是一个谎。
    // 长度必须恰好等于轴数：短一截就是"没说那根轴去哪"，那不是位姿。
    [[nodiscard]] bool moveTo(const std::vector<double> &act)
    {
        if (act.size() != joints_.size())
            return false;
        for (std::size_t i = 0; i < joints_.size(); ++i)
            if (!joints_[i].contains(act[i]))
                return false; // 任一越界 → 整台不动
        for (std::size_t i = 0; i < joints_.size(); ++i)
            joints_[i].moveTo(act[i]);
        return true;
    }

    // 正交轴通用提取（供各正交轴子类 toAngles 复用，非正交轴子类不用它）：把关节轴补成正交 U∈SO(3)
    //（缺的第 3 列 = 前两轴叉积），E=UᵀRU 还原标准内旋 XYZ，返回 {θ₁,θ₂,θ₃}(°)。子类按自身轴数截断即作动量。
    [[nodiscard]] std::array<double, 3> intrinsicXYZ(const SO3 &R) const;

    // 关节基下的朝向 E = UᵀRU（U = orthoBasis）：在 E 里第 i 根关节就是第 i 根坐标轴，双轴位形即 E = Rx(θ₁)·Ry(θ₂)。
    // 供正交轴子类写自己的闭式反解（intrinsicXYZ 也建在它上面）。
    [[nodiscard]] LinAlg::Mat3 jointBasis(const SO3 &R) const;

private:
    // 把关节轴补成正交 3×3：第 3 列缺则用前两轴叉积补(双轴→û₁×û₂)。要求各轴正交、N≥2(任何 pan-tilt 皆是)。
    [[nodiscard]] LinAlg::Mat3 orthoBasis() const;

    // 关节表 [主]：轴向 + 作动范围，按复合顺序排列。**私有持有**（见类注：从前是公开继承）。
    std::vector<Joint> joints_;
};

// ── GimbalModel inline 实现（类外，header-only）─────────────────
inline SO3 GimbalModel::toOrientation() const
{
    constexpr double D2R = SO3::kPi / 180.0;
    SO3 R; // 单位
    for (const Joint &j : joints_)
        R = R * SO3::exp(j.value() * D2R * j); // 逐轴轴角指数(各保证正交)再复合
    return R;
}

inline LinAlg::Mat3 GimbalModel::jointBasis(const SO3 &R) const
{
    const LinAlg::Mat3 U = orthoBasis();
    return U.transpose() * R * U;
}

// ── 退化（奇异）的完整分类：**奇异 ⟺ 第一根轴与第三根轴共线** ──────────────────
// 三轴链 E = R₁(θ₁)·R₂(θ₂)·R₃(θ₃)，中间那根轴把首尾两根拧到共线时，首尾就只剩一个自由度：
//   · **Tait–Bryan（三轴互异，本模型 x-y-z）**：θ₂ = ±90° 时首尾共线。+90° 只定 θ₁+θ₃，−90° 只定 θ₃−θ₁。
//   · **Euler（首尾同轴，如 z-x-z）**：θ₂ = 0° 或 180° 时首尾共线。0° 定 θ₁+θ₃，180° 定 θ₁−θ₃。
//   本仓两个模型都是 Tait–Bryan，故**只有中间轴 ±90° 这一族**；将来真加了 Euler 型子类，
//   按同一条规矩办即可：**把第三轴的量折进与它共线的那根（三轴链里就是第一根），第三轴取 0**，
//   同向相加、反向相减。（双轴的 PanTiltModel 不在此列：位形环面 → SO(3) 是单射，位形本身从不含糊；
//   它的极点分支治的是"剩余翻滚判支"在那里失效，不是位形多解。）
//
// **两极是多解不是无解**（2026-09-20 用户裁定）：θ₂ = ±90° 时 cos θ₂ = 0，常规两式用到的
// E(1,2)/E(2,2)/E(0,1)/E(0,0) 同时趋零，atan2 退化成 atan2(0,0)——数值上是噪声，而数学上是
// **一族解**：θ₂ = +90° 只定 θ₁+θ₃，θ₂ = −90° 只定 θ₃−θ₁。既然是多解，就该在算法层收成**一个
// 确定的代表**，而不是把烂摊子丢给显示层去判"解不出"：取 **θ₃ = 0，把它折进 θ₁**，
// 两支合成一式 θ₁ = atan2(sinθ₂·E(1,0), E(1,1))——与 PanTiltModel::fromOrientation 的极点分支同源。
// 于是同一个朝向恒得同一组三角，正反解在两极也闭合。
// **注意它治的是"正好在极点"**：离极点还有零点零几度时公式并不退化、解是唯一的，但方位角对指向的
// 条件数会炸（高度 89.95° 时俯仰动 0.05°、方位甩 44°）。那是这套参数化的固有性质，不是缺陷。
inline std::array<double, 3> GimbalModel::intrinsicXYZ(const SO3 &R) const
{
    constexpr double R2D = 180.0 / SO3::kPi;
    // **带宽取 ±0.1°，不是"正好 90°"**（2026-09-20 用户裁定：0.2° → 0.05° → 0.1°，见下）：严格的 90° 谁也到不了——浮点会丢精度，
    // 设备更有误差。落在带内就按极点收，换来的是读数**稳定**：带外 0.05° 处俯仰动一点方位就甩几十度。
    // 代价明码：带内报出的三角是**代表**而非精确分解，重新合成会与原朝向差一点（量级 ≈ |θ₃|·sin(带宽)，
    // 实测见探针；指向误差不超过 2·sin(带宽) ≈ 0.2°，且只发生在"光已经指着天顶"的时候）。
    // **带宽该盖住"水平电机误差投到光束上的那个量"**（2026-09-20 实机定标）：铭辰下单天顶时水平差 0.11°，
    // 光束离云台自身极点 28°，投影后 0.11°·sin(28°) ≈ 0.05° —— 光就停在距天顶 0.05° 处。带宽 0.05° 恰好卡在
    // 边界上时灵时不灵，故取 0.1° 留一倍余量。换设备（水平精度不同）就该重算这个数。
    constexpr double kPoleCos = 1.7453284e-3; // = sin(0.1°) = cos(89.9°)
    const LinAlg::Mat3 E = jointBasis(R);
    const double e02 = E(0, 2) < -1.0 ? -1.0 : (E(0, 2) > 1.0 ? 1.0 : E(0, 2)); // sin θ₂
    const double c2 = std::hypot(E(0, 0), E(0, 1));                             // |cos θ₂|
    if (c2 <= kPoleCos)
        return {SO3::Wrap360(std::atan2(e02 * E(1, 0), E(1, 1)) * R2D), // θ₁（θ₃ 已折进来）
                std::asin(e02) * R2D,                                   // θ₂ = ±90°
                0.0};                                                   // θ₃ 取 0 作代表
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

// ============================================================
// WorldModel — 世界系 ENU，本质是一台「三正交轴、内旋」的虚拟云台
//
// 关键洞见：世界系不是独立概念，它就是个 GimbalModel——az/el/roll 即这台三轴虚拟云台的作动量。
// 三轴取 û₁=-ẑ(方位,真北顺时针)、û₂=x̂(高度,抬头为正)、û₃=û₁×û₂=-ŷ(翻滚)，正是 orthoBasis 补出的正交基。
// 反解：三正交轴直接 XYZ 提取。
//
// **一个实例就是一个世界朝向**：安装标定是一个，本次目标是另一个，两者同类不同值。
// `at()` 是唯一的具名构造口（裸构造只给出归零位，即水平正北）；越界返空。
// **翻滚有默认值 0**：指向是 S² 上的一点、朝向是 SO(3) 上的一点，同一指向的全部朝向构成陪集
// R·SO(2)，翻滚是那根纤维的坐标。对"我要指哪"而言它不关心，给个代表元即可；对"基座架成什么样"
// 而言它是实打实的物理，那一处必须显式给。
// ============================================================
class WorldModel : public GimbalModel
{
public:
    WorldModel() : GimbalModel({{{0.0, 0.0, -1.0}, 0.0, 360.0},     // az 方位
                                {{1.0, 0.0, 0.0}, -90.0, 90.0},     // el 高度
                                {{0.0, -1.0, 0.0}, -180.0, 180.0}}) // roll 翻滚
    {
    }

    // 具名构造口：摆到这个世界朝向。空 = 三个数里有越界的。
    [[nodiscard]] static std::optional<WorldModel> at(const double azimuth, const double elevation,
                                                     const double roll = 0.0)
    {
        WorldModel w;
        if (!w.moveTo({azimuth, elevation, roll}))
            return std::nullopt;
        return w;
    }

    [[nodiscard]] double azimuth() const { return axis(0).value(); }
    [[nodiscard]] double elevation() const { return axis(1).value(); }
    [[nodiscard]] double roll() const { return axis(2).value(); }

    // 朝向 → 世界三角。三轴范围覆盖 intrinsicXYZ 的值域，故实际恒摆得成。
    [[nodiscard]] static std::optional<WorldModel> fromOrientation(const SO3 &R)
    {
        WorldModel w;
        const auto e = w.intrinsicXYZ(R);
        if (!w.moveTo({e[0], e[1], e[2]}))
            return std::nullopt;
        return w;
    }
};

// ============================================================
// PanTiltModel — 双轴 pan(绕 -ẑ) + tilt(绕 x̂)，内旋，ENU。R = Rz(-pan)·Rx(tilt)。
//
// **本类是位形，不是指向**（2026-09-15 用户定案；算法层只谈位形，拒绝拿"指向"混淆概念）：
//   · **位形空间** = 两根转轴各一圈 = 环面 T²：水平 [0°,360°) × 俯仰 (−180°,180°]。关节范围写死成这一对（2026-09-12 起
//     不由 ctor 填）：它是双轴云台这一数学对象的全部位形，不是哪台设备的行程。
//   · **正解是单射**：Rz(−p)·Rx(t) = Rz(−p')·Rx(t') ⇒ Rz(p'−p) = Rx(t'−t) ⇒ 两边都是单位阵。环面上每个位形各得一个
//     SO(3) 朝向，**两极也不例外**——"两极处水平角任意"说的是指向，不是位形。
//   · **像是 SO(3) 里的二维子集**：双轴表达不了一般姿态。它恰是世界模型（前两轴相同）把第三轴（翻滚，−ŷ）钉在 0 的那部分。
//
// **历史（勿复活）**：2026-09-12 ~ 09-15 俯仰曾收在 [0°,90°] 再 [−90°,90°]，理由是"(p,t) 与 (p+180°,180°−t) 指向相同、
// 二义"——那是把指向当成了位形：两者**朝向不同**（翻滚差 180°），在位形空间里本就是两个点。收窄的后果是半个环面装不进来
// （实测俯仰 92° 换不出世界角）。同日还否过两个补丁：另开"正向定义域 ±180"、把翻滚压成 bool 隐藏轴（两极出现两种表示）。
//
// **设备行程不在这儿**：某台云台够不够得着由**官邸**按协议定、造斗 / 组包时查（MCZT 俯仰 −2°~+92°、sqaf 0°~90°），
// 与本类的范围互不抄数（2026-09-15 用户："小解耦"）。发给电机的最后一道闸仍是 `McztVocab::*2Code` 里的钳位。
//
// **反解 `fromOrientation`：朝向 → 位形**（闭式，见函数注）。像集内精确（含两极）；像集外（如带安装标定的目标）保第三轴
// 方向不变、按剩余翻滚就近选支，见 [[project_gimbal_inverse_kinematics]]。
// ============================================================
class PanTiltModel : public GimbalModel
{
public:
    // 无参：见类注——这两对数是双轴云台的全部位形，不是哪台设备的行程（那归官邸），故没有可填的余地。
    // 裸构造给出的是**归零位**（pan=0, tilt=0），一个真实合法的位形。
    PanTiltModel()
        : GimbalModel({{{0.0, 0.0, -1.0}, 0.0, 360.0},   // pan：环形一周
                       {{1.0, 0.0, 0.0}, -180.0, 180.0}}) // tilt：环形一周（位形环面的另一个圆）
    {
    }

    // 具名构造口：摆到这个位形。空 = 出了位形范围（水平超出一周 / 俯仰超出 ±180°）；设备范围不在此判（归官邸）。
    [[nodiscard]] static std::optional<PanTiltModel> at(const double pan, const double tilt)
    {
        PanTiltModel m;
        if (!m.moveTo({pan, tilt}))
            return std::nullopt;
        return m;
    }

    [[nodiscard]] double pan() const { return axis(0).value(); }
    [[nodiscard]] double tilt() const { return axis(1).value(); }

    // 两个位形之间的**距离**（°）：两轴各取圆周差，取较大者（2026-09-16 由 panDistance 扩展，用户提出）。
    //   · **圆周差**：位形环面上两根轴都是一圈，0° 与 360°（俯仰 −180° 与 180°）是同一处，直接相减在跨零时会得出近
    //     一整圈的假距离——实机（2026-09-15）：命令 0°、停在 359.97°，差 359.97 实为 0.03。算法（用户提出）：两角差的
    //     绝对值超过半周，就取 360 − |差|；先对 360 取模，入参带整圈也照样对。
    //   · **取较大者**：保持"每轴都在容差内"的含义，族级收集器的容差照旧按单轴度数给。**不用两个方向之间的球面夹角**
    //     ——那是"指向"的度量，本类是位形。
    // 住本类而非算法层：算法层没有"水平 / 俯仰"的前置概念，"两根轴都是一圈"正是本模型陈述的事实（用户 2026-09-16）。
    [[nodiscard]] static double distance(const PanTiltModel &a, const PanTiltModel &b)
    {
        const auto circular = [](const double x, const double y)
        {
            const double d = std::fmod(std::abs(x - y), 360.0);
            return d > 180.0 ? 360.0 - d : d;
        };
        return std::max(circular(a.pan(), b.pan()), circular(a.tilt(), b.tilt()));
    }

    // 朝向 → 位形（闭式，2026-09-15 按位形重写）。记 E = jointBasis(R)，位形 (p, t) 满足 E = Rx(p)·Ry(t)。
    //   · 第三列 E·e₃ = (sin t, −sin p·cos t, cos p·cos t)。(p, t) 与 (p+180°, 180°−t) 给出同一列、朝向差绕第三轴 180°，
    //     故第三列定出两支，**由剩余翻滚 θ₃ = atan2(−E₀₁, E₀₀) 选支**：|θ₃| ≤ 90° 取 |t| ≤ 90° 那支，否则取另一支。
    //     像集内 θ₃ 恰为 0 或 ±180°，选支精确；像集外两支第三列都与目标一致，取翻滚更近的那支。
    //   · 两极（cos t = 0）第三列不含 p，改读第二行：E₁₀ = sin p·sin t、E₁₁ = cos p（按剩余翻滚为 0 取）。
    // 值域恰是位形范围，实际恒摆得成；设备范围由官邸造斗时查。
    [[nodiscard]] static std::optional<PanTiltModel> fromOrientation(const SO3 &R)
    {
        constexpr double R2D = 180.0 / SO3::kPi;
        // 带宽同 intrinsicXYZ（±0.1°，见那里的长注）：命令路径上同样不该让 pan 在天顶附近乱甩。
        constexpr double kPoleCos = 1.7453284e-3; // = sin(0.1°)：|cos t| 低于它按两极处理
        PanTiltModel m;
        const LinAlg::Mat3 E = m.jointBasis(R);
        const double s = E(0, 2);                      // sin t
        const double c = std::hypot(E(0, 0), E(0, 1)); // |cos t|
        double tilt = std::atan2(s, c) * R2D;           // 先取 |t| ≤ 90° 那支
        double pan = 0.0;
        if (c > kPoleCos)
        {
            pan = std::atan2(-E(1, 2), E(2, 2)) * R2D;
            if (std::abs(std::atan2(-E(0, 1), E(0, 0)) * R2D) > 90.0) // 剩余翻滚越过 ±90°：另一支
            {
                pan += 180.0;
                tilt = (tilt >= 0.0 ? 180.0 : -180.0) - tilt;
            }
        }
        else
            pan = std::atan2(s * E(1, 0), E(1, 1)) * R2D; // 两极
        if (!m.moveTo({SO3::Wrap360(pan), tilt}))
            return std::nullopt;
        return m;
    }
};
