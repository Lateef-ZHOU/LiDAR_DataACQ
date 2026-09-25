#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <vector>
#include <QColor>
#include <QDateTime>
#include <QObject>
#include <QQuickItem>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <QVector>

#include "QuickChartItem.h"

// ============================================================
// WindBarbChart.h —— 风羽图（时间 × 高度，每格一根风羽）
//
// **2026-09-20 由 QCustomPlot 改写为 Qt Quick 场景图自绘**（见记忆 project-qml-migration）。
// 数据模型（环形矩阵）与档位表逻辑原样照搬，换的只是最后一步：从"对 painter 下命令"改成"吐顶点"。
// 从前的 WindBarbPlottable（图元）+ WindBarbPanel（画布）两层合并成一个 WindBarbItem——
// 画布那层的活（轴、刻度、网格、边框、主题）全归共用底座 QuickChartItem 了。
//
// **全部风羽进一个几何节点、一次 draw call**：逐顶点着色（QSGVertexColorMaterial），颜色随风速变，
// 所以用不了底座那种单色节点。粗线照样自己摊成三角形（RHI 下线宽恒按 1）。
//
// **抽稀的理由变了**：从前逐根 QPainter 画，抽稀是性能刚需；现在几万根也就是一次 draw call，
// 只剩"别糊成一团"这一个理由——所以判据也跟着换成了**纯可读性的**（见下 kBarbFootprintMinPx）。
//
// 数据模型：扁平环形矩阵。一次风廓线反演 = 一列（一个时刻 × 一列高度档上的 speed/dir）。
//   time_   [W]      每列时间（秒）
//   height_ [H]      共享高度网格（首列设定，假定逐列一致）
//   speed_  [W*H]    行优先 [col*H + h]
//   dir_    [W*H]    风向（度，气象"来向"，真北顺时针）
//   head_/count_     环形：head 指最旧列，满则新列覆盖最旧、head 前移（O(1) 移位）
// 投喂：worker 发风廓线信号 → 官邸接到 WindBarbChart::appendColumn（GUI 线程）→ 本类，
//   环形矩阵全程只 GUI 线程碰。
//
// **抽稀零参数**（2026-09-23 改，用户裁定）：从前由「最多风羽」旋钮定显示数量——那是个随分辨率漂
//   的量，用户没法判断该填多少（默认 200×200 在 1000×600 的绘图区上给出 3 px 的风羽，就是个点）。
//   现在反过来：**先定一根风羽最少要占多少像素，再由绘图区尺寸反推能画几根**。
//
// **横轴不等距，所以抽稀必须分桶**（2026-09-23 用户指出）：
//   四步（用户定）：① 分桶 ② 桶内取**首值**（不平均——风向的算术平均是错的，350° 与 10°
//   会平均出 180°；真要平均得走向量平均，且向量平均风速与标量平均风速物理含义不同，属气象
//   惯例，等问过师兄再说。首值是唯一不必先回答这个问题的选法）③ 风羽用**桶的坐标**而非自己的
//   坐标 ⇒ 坐标规范化 ④ 绘图。**空桶不画**：没数据就没风羽，别让插值冒充实测。
//
// **桶长是 2 的幂，且锚在绝对零点**（2026-09-23 用户定）。两条各买一样东西：
//   · **2 的幂 ⇒ 桶嵌套**：跨一档，每桶精确裂成两桶 / 两桶精确并成一桶，新显示的是旧显示的
//     细化，不重新洗牌 ⇒ 缩放丝滑。（注意是**每轴 2 合 1**，横纵各自缩放；两轴同时跨档才是 4 合 1。）
//   · **锚在绝对零点 ⇒ 平移不抖**：桶边界不随视口走，故选中哪几列与视口位置无关。
//   取「像素宽 ≥ kBarbCellMinPx 的最小 2 的幂」⇒ 桶宽恒落在 [kBarbCellMinPx, 2×) 这个**两倍带**里
//   ⇒ 风羽尺寸随之在 [60, 120) 连续变化。**「缩小到阈值就合并、放大到阈值就解体」不必单独写，
//   它是这个式子的结果。**
//   代价：两端必然切到半个桶 ⇒ **桶心出界就整桶不画**，否则边上永远挂半根风羽。
//
// **横向桶长的量纲是「秒」，不是「列下标」**（这是本图与 GMBAngleChart 的分水岭）：
//   列是「一次风廓线反演」，周期随云台行程 / 停稳 / 累积而变，任务停停开开还会留下大洞
//   ⇒ **下标等距 ≠ 时间等距**。2^k 列会让 10 小时停机与 1 分钟间隔占一样宽；2^k 秒锚在 epoch
//   同样完美嵌套，时间轴还是诚实的。（此前按列下标 `c += stride` 跳、却按各列真时刻画，
//   两列相隔两秒而都活过 stride 就画在同一处——那时写的「格距恒 ≥ 格距下限」**只对平均格距
//   成立、逐对是假的**，采集周期大致周期时看不出来，一停机或一缩放就现形。）
// **纵向桶长的量纲是「门」**：height_ 是等差网格 ⇒ 门号即下标，1 门 = 原生分辨率 = 缩放下限
//   （HOM 150 m / CDL 60 m，再放大也没有更多信息）。纵向「下标」与「距离」本来就是一回事，
//   没有横向那个矛盾。
//
// 独占空间模型：数据点 = 杆中点（旋转原点），风羽绕它转一圈扫出一个圆（半径 = 最远伸展 =
//   kBarbReach × 杆长），取其外接正方形为「要求独占空间」，相邻不得干涉。
//   两轴各算各的桶长 ⇒ 格子大概率不是正方（如 70×90）；**取较小的那条边**当正方形边长，
//   风羽各向同性，短边放不下就是放不下。
//   **留缝按比例不按绝对像素**（kBarbFill）：缩放时缝跟着一起放大，观感才稳。
//   **而且留缝归绘制器、分桶只管切格子**——「独占空间」与「不重叠」不是两个约束，是一个。
//   杆长 = 独占正方形 / (2·kBarbReach)（各向同性、与风向无关）。
//
// 渲染：风速 → 羽毛分解（满羽 kFullFeatherSpeed=4m/s、半羽 kHalfFeatherSpeed=2m/s，
//   ≥kMaxSpeed=24 即满羽 6 根并封顶）；颜色蓝→红随风速升高、≥kMaxSpeed 恒红。三个阈值是常量，
//   **师兄档位表若有出入只改它们即可**。静风标记从前是个小空心圈，现在是同样大小的小方块
//   （几何直出画不了圆；这个尺寸下看着一样）。
// ============================================================

struct WindBarbConfig
{
    int heightBins; // H：高度档数（固定网格，来自门数）
    int maxColumns; // W：最大列数（时间窗容量），满则环形覆盖最旧
};

// ============================================================
// WindBarbItem —— 图本体（自绘 item）
// ============================================================
class WindBarbItem final : public QuickChartItem
{
    Q_OBJECT
public:
    explicit WindBarbItem(const WindBarbConfig &cfg) : cfg_(cfg)
    {
        xAxis_.timeAxis = true;
        xAxis_.title = QStringLiteral("时间");
        yAxis_.title = QStringLiteral("高度 (m)");
        // 缩放动画**开着**（基类默认即开）。2026-09-25 曾因"跨档时风羽成对并起来是硬切"
        // 一度关掉，实看之后改回来：坐标轴本身是连续滑的，绝大部分视觉变化因此是渐变的，
        // 跨档那一下只是其中一瞬——比"整个画面一步跳过去"好得多。
        time_.assign(cfg_.maxColumns, 0.0);
        height_.assign(cfg_.heightBins, 0.0f);
        speed_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins,
                      std::numeric_limits<float>::quiet_NaN());
        dir_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins, 0.0f);
    }

    // [主] 追加一列。height/speed/dir 长度须 ≥ H；首列设定共享高度网格。满则覆盖最旧列。
    // timeKey = 秒。不重画——全幅随后由 updateExtent 一并推下来。
    void appendColumn(const double timeKey, const QVector<double> &height, const QVector<double> &speed,
                      const QVector<double> &dir)
    {
        const int H = cfg_.heightBins;
        if (speed.size() < H || dir.size() < H || height.size() < H)
            return; // 防御：列长不足，丢弃

        if (!heightSet_)
        {
            for (int h = 0; h < H; ++h)
                height_[h] = static_cast<float>(height[h]);
            heightSet_ = true;
            // **纵向缩放下限 = 一个门**（HOM 150 m / CDL 60 m）：原生分辨率，再放大没有更多信息。
            // 纵向的「下标」与「距离」本来就是一回事，所以这个下限两种说法同一个数。
            if (H > 1)
                yAxis_.minSpan = std::abs(static_cast<double>(height_[1] - height_[0]));
        }

        int slot;
        if (count_ < cfg_.maxColumns)
            slot = (head_ + count_++) % cfg_.maxColumns; // 未满，尾部追加
        else
        {
            slot = head_;                          // 满，覆盖最旧列
            head_ = (head_ + 1) % cfg_.maxColumns; // head 前移
        }
        time_[slot] = timeKey;
        const size_t base = static_cast<size_t>(slot) * H;
        for (int h = 0; h < H; ++h)
        {
            speed_[base + h] = static_cast<float>(speed[h]);
            dir_[base + h] = static_cast<float>(dir[h]);
        }
    }

    // [主] 报数据全幅 + 重画。**全幅 = 环形缓冲里真有的东西**，不再被旋钮掐窄
    // （2026-09-24 删「时间窗 / 高度范围」两个旋钮：它们与滚轮缩放 / 拖动在抢同一份活，
    //  而且留着会让人拖两下就以为到头了——其实是旋钮在挡，缓冲里还有 24 小时的数据）。
    // 报的是全幅不是视口：用户缩放 / 拖动中时 setDataExtentX/Y 只挪界、不动视口。
    // **抽稀不在这儿**：它由绘图区像素现推（见 drawMarks），不是参数。
    void updateExtent()
    {
        if (count_ > 0)
        {
            const double hi = time_[slotAt(count_ - 1)]; // 列按时间升序追加
            const double lo = time_[slotAt(0)];          // 环里最老的一列
            setDataExtentX(lo, hi > lo ? hi : lo + 1.0);     // 只有一列时给个非零跨度，免得轴退化
        }
        if (heightSet_ && cfg_.heightBins > 1)
            setDataExtentY(height_[0], height_[cfg_.heightBins - 1]);
        refresh();
    }

protected:
    // 全部风羽 = 一个逐顶点着色的几何节点（一次 draw call）
    int drawMarks(QSGNode *clip, int firstIndex, const QRectF &plot) override;

    // ── 向基类声明自己的网格（2026-09-25）──────────────────────────────────────
    // 基类据此在**跟随时**把视口两端外扩到整桶。不扩的话两端那半个桶的桶心落在视口外、
    // 整桶不画 ⇒ **最新一列有可能一小时不显示**（24 h 跨度下桶长 ≈ 2.3 h，桶心在
    // (j+0.5)·binSec，最新一列落在桶的前半段时桶心就大于视口右界）。
    //
    // 在此之前这件事是本类自己做的（`snapFollowingToBins` 直接去读基类的 followX_/followY_）——
    // **子类伸手进交互状态做布局决策**。现在反过来：基类问「你的格子在哪」，本类只答格子，
    // 跟不跟随是基类自己的事。
    //
    // step 是**本帧算出来的**（桶长随跨度变），不是常量——基类的口允许这样。
    // 形参是**假设的跨度**：缩放要问"落到目标跨度之后桶有多大"（见基类 gridX 的说明）。
    [[nodiscard]] std::optional<AxisGrid> gridX(const double span) const override
    {
        const QRectF r = plotRect();
        if (r.isEmpty() || !(span > 0.0))
            return std::nullopt;
        const auto [lo, hi] = cellBand(r.width());
        return AxisGrid{0.0, binSecFor(span, r.width()), lo, hi}; // 桶锚 epoch ⇒ 原点 0
    }

    [[nodiscard]] std::optional<AxisGrid> gridY(const double span) const override
    {
        const QRectF r = plotRect();
        if (r.isEmpty() || !heightSet_ || cfg_.heightBins < 2 || !(span > 0.0))
            return std::nullopt;
        const double gateM = static_cast<double>(height_[1] - height_[0]);
        if (gateM == 0.0)
            return std::nullopt;
        const double pxPerGate = std::abs(gateM) * r.height() / span;
        // 原点要落在**格子的外沿**上。桶 j 的中心是 height_[0] + (j·gatesPerBin + gatesPerBin/2 − 0.5)·gateM，
        // 故它的下沿在 height_[0] − gateM/2 处起算——差的这半个门不改的话，界会整体偏半个门，
        // 最底下那根就贴着边。
        const auto [loN, hiN] = cellBand(r.height());
        return AxisGrid{height_[0] - gateM * 0.5, gatesPerBinFor(pxPerGate) * gateM, loN, hiN};
    }

private:
    [[nodiscard]] int slotAt(const int logicalCol) const { return (head_ + logicalCol) % cfg_.maxColumns; }

    // ── 格宽档位：相邻两档相差 2^kBandExp 倍 ──────────────────────────────────────
    // **这是 1:2 与 1:4 的唯一区别**（用户 2026-09-25 的判断，照此收敛成一个常量）：
    // 改 kBandExp 一个数，档位间隔、像素带宽、格子数区间**全部自洽地跟着变**，别处不用动。
    //   kBandExp = 1 ⇒ 档位 2 的幂，格子像素边长落在 [cellMin, 2·cellMin)，跨档频繁但幅度小
    //   kBandExp = 2 ⇒ 档位 4 的幂，落在 [cellMin, 4·cellMin)，跨档减半但一次 4 合 1
    // 代价：带宽越大，风羽尺寸在带内的摆幅越大（1:4 时 30~120 px），两轴独立取档时
    // 格子长宽比最坏也差这么多。
    static constexpr int kBandExp = 2;
    static constexpr double kBandRatio = 1 << kBandExp;

    // 「≥ need 的最小 2^(kBandExp·k)」。need 非正或非有限时交 1。
    [[nodiscard]] static double stepAtLeast(const double need)
    {
        if (!std::isfinite(need) || !(need > 1.0))
            return 1.0;
        return std::exp2(kBandExp * std::ceil(std::log2(need) / kBandExp));
    }

    // **视口允许的格子数区间**，交给基类量化时钳用（见 QuickChartItem::AxisGrid::minCells）。
    // 由「格子像素边长 ∈ [cellMin, kBandRatio·cellMin)」直接反解：
    //   n ∈ ( 像素/(kBandRatio·cellMin), 像素/cellMin ]
    // **只跟绘图区尺寸有关、与跨度无关**——正因如此，把 n 钳进这个区间就断掉了
    // 「算 q → 量化改跨度 → q 换档」那个反馈环。
    [[nodiscard]] static std::pair<int, int> cellBand(const double px)
    {
        const int hi = std::max(1, static_cast<int>(std::floor(px / kBarbCellMinPx)));
        const int lo = std::max(1, static_cast<int>(std::floor(px / (kBandRatio * kBarbCellMinPx))) + 1);
        return {std::min(lo, hi), hi};
    }

    // 桶长：横向按秒、纵向按门。两处调用（drawMarks 与 gridX/gridY）必须同一个式子，
    // 否则对齐对到别的格子上去，反而更糟。
    [[nodiscard]] double binSecFor(const double span, const double plotWidth) const
    {
        return (span > 0.0 && plotWidth > 0.0) ? stepAtLeast(kBarbCellMinPx * span / plotWidth) : 1.0;
    }
    [[nodiscard]] int gatesPerBinFor(const double pxPerGate) const
    {
        return static_cast<int>(stepAtLeast(kBarbCellMinPx / std::max(1e-9, pxPerGate)));
    }


    // 一根风羽要几个「段」（杆 + 羽毛 / 静风标记），每段 6 个顶点。先数后写，两趟。
    [[nodiscard]] static int barbUnits(double speed);
    // 写一根风羽，返回写入的顶点数
    static int writeBarb(QSGGeometry::ColoredPoint2D *v, double x, double y, double speed, double dirDeg,
                         double sizePx);
    // 一段粗线 = 两个三角形（6 顶点），逐顶点同色
    static int writeSegmentColored(QSGGeometry::ColoredPoint2D *v, double x0, double y0, double x1, double y1,
                                   double half, const QColor &color);
    [[nodiscard]] static QColor colorForSpeed(double speed);

    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kMaxSpeed = 24.0;        // ≥此：满羽 + 恒红（6 根满羽 = 24/4）
    static constexpr double kFullFeatherSpeed = 4.0; // 一根满羽代表的风速 (m/s)
    static constexpr double kHalfFeatherSpeed = 2.0; // 一根半羽代表的风速 (m/s)
    // 风羽绕数据点(=杆中点)旋转的最远伸展 / 杆长：尾端满羽 tip 距中点 sqrt((L/2+skew)²+featherLen²)，
    // skew=0.15L、featherLen=0.42L → ≈0.77L；取 0.8 留点余量。独占正方形边长 = 2·kBarbReach·杆长。
    static constexpr double kBarbReach = 0.8;
    static constexpr double kBarbLineWidth = 1.4; // 风羽线宽（像素）

    // ── 可读性判据：一根风羽该占多大（2026-09-23 定）──────────────────────────────────
    // 约束不是"整体看得见"，是**相邻两根羽毛要能分开**——那是最先糊掉的地方。推导：
    //   羽毛与杆的夹角 = atan(featherLen / skew) = atan(0.42 / 0.15) ≈ 70°，沿杆间距 0.15·杆长
    //   ⇒ 相邻羽毛的**垂直**间隔 d = 0.15·sin70°·杆长 ≈ 0.141·杆长。
    //   d ≥ 5 px 能「一眼数清六根」，d ≥ 3 px 才只是「勉强分辨两根」。
    //
    // **2026-09-25 实看之后下调到 30**（用户看实机画面定的：60 太稀、间距太大，预感减半仍可读）。
    // 我看不到画面，这是**视觉判断，以看得见的人为准**。代价明码：
    //   · 独占正方形在两倍带内是 30~60 px ⇒ 杆长 18.75~37.5 ⇒ **d 在 2.6~5.3 px 之间**；
    //   · 也就是说**带的下端已经低于「数清六根」那条线**，落在「分辨得出两根」这一档。
    //   · 换来的是风羽密度 ×4（两个方向各 ×2）。
    // **嫌糊就调大这个数，嫌稀就调小**，60 是原来的值、40 是折中。别去动 kBarbReach 或羽毛几何。
    static constexpr double kBarbFootprintMinPx = 30.0;

    // 留缝**按比例**不按绝对像素（用户 2026-09-23）：缩放时缝跟着一起放大，观感才稳；
    // 给绝对值的话放大后风羽涨、缝不涨，看着就挤。格子里 kBarbFill 归风羽，余下均分到四周。
    // **这不是「独占空间 + 间距」两个约束，是一个**：分桶只管切格子，格子里怎么留白归绘制器。
    // 2026-09-25 由 0.85 提到 0.92（用户："提高占比，间距减小一些"）：留白从 15% 收到 8%。
    static constexpr double kBarbFill = 0.92;

    // 桶的像素边长下限 = 独占正方形下限 / 占比。桶宽取「≥ 此值的最小 2 的幂」⇒ 实际恒落在
    // [kBarbCellMinPx, 2·kBarbCellMinPx) 这个**两倍带**里 ⇒ 风羽尺寸随之在 [60, 120) 连续变化。
    // 「缩小到阈值就合并、放大到阈值就解体」不必单独写，它是这个式子的结果。
    static constexpr double kBarbCellMinPx = kBarbFootprintMinPx / kBarbFill; // ≈ 70.6

    WindBarbConfig cfg_;

    std::vector<double> time_;  // W
    std::vector<float> height_; // H
    std::vector<float> speed_;  // W*H
    std::vector<float> dir_;    // W*H（度）
    int head_ = 0;
    int count_ = 0;
    bool heightSet_ = false;

    // 本帧选中的列（每桶首值）。只在 drawMarks 里用，clear() 复用容量、帧内不分配。
    // 渲染线程碰，但 updatePaintNode 期间 GUI 线程是阻塞的，与 time_/speed_ 同一口径。
    std::vector<int> binPick_;
};

// ============================================================
// WindBarbItem —— inline 实现
// ============================================================

inline QColor WindBarbItem::colorForSpeed(const double speed)
{
    // 蓝→红随风速升高：hue 240(蓝)→0(红) over [0, kMaxSpeed]，过青/绿/黄/橙；≥kMaxSpeed 恒红。
    const double t = std::clamp(speed / kMaxSpeed, 0.0, 1.0);
    return QColor::fromHsvF((240.0 / 360.0) * (1.0 - t), 0.85, 0.95);
}

inline int WindBarbItem::barbUnits(const double speed)
{
    if (speed < kHalfFeatherSpeed * 0.5)
        return 2; // 杆 + 静风标记
    const int halfUnits = static_cast<int>(std::lround(std::min(speed, kMaxSpeed) / kHalfFeatherSpeed));
    return 1 + halfUnits / 2 + halfUnits % 2; // 杆 + 满羽 + 半羽
}

inline int WindBarbItem::writeSegmentColored(QSGGeometry::ColoredPoint2D *v, const double x0, const double y0,
                                             const double x1, const double y1, const double half,
                                             const QColor &color)
{
    const auto ax = static_cast<float>(x0);
    const auto ay = static_cast<float>(y0);
    const auto bx = static_cast<float>(x1);
    const auto by = static_cast<float>(y1);
    const float dx = bx - ax;
    const float dy = by - ay;
    const float len = std::hypot(dx, dy);
    if (len < 1e-6f)
        return 0;
    const auto h = static_cast<float>(half);
    const float nx = -dy / len * h;
    const float ny = dx / len * h;
    const auto r = static_cast<uchar>(color.red());
    const auto g = static_cast<uchar>(color.green());
    const auto b = static_cast<uchar>(color.blue());
    v[0].set(ax + nx, ay + ny, r, g, b, 255);
    v[1].set(ax - nx, ay - ny, r, g, b, 255);
    v[2].set(bx + nx, by + ny, r, g, b, 255);
    v[3].set(bx + nx, by + ny, r, g, b, 255);
    v[4].set(ax - nx, ay - ny, r, g, b, 255);
    v[5].set(bx - nx, by - ny, r, g, b, 255);
    return 6;
}

// 与从前的 drawBarb 逐行同构，只是把 painter->drawLine 换成写顶点。
inline int WindBarbItem::writeBarb(QSGGeometry::ColoredPoint2D *v, const double x, const double y,
                                   const double speed, const double dirDeg, const double sizePx)
{
    const QColor color = colorForSpeed(speed);
    const double half = kBarbLineWidth / 2.0;
    int n = 0;

    // dirDeg = 气象"风的来向"(真北顺时针)。杆指向上风端；屏幕 y 向下 → 角度 (90-dir)、sin 取负。
    const double th = (90.0 - dirDeg) * kPi / 180.0;
    const double ux = std::cos(th), uy = -std::sin(th); // 杆方向（杆头 → 上风端/尾端）
    const double sx = -uy, sy = ux;                     // 羽毛伸出方向（杆的一侧）

    // 旋转原点 = 数据点 = 杆中点：杆头(无羽)、尾端(有羽)各朝相反方向伸出半根 sizePx，
    // 使 0°/90° 等各朝向的风羽都以数据点居中、同列对齐。
    const double halfLen = sizePx * 0.5;
    n += writeSegmentColored(v + n, x - ux * halfLen, y - uy * halfLen, x + ux * halfLen, y + uy * halfLen, half,
                             color);

    // 静风：小方块（从前是小空心圈，这个尺寸下看着一样），无羽毛
    if (speed < kHalfFeatherSpeed * 0.5)
    {
        const double r = sizePx * 0.12;
        n += writeSegmentColored(v + n, x - r, y, x + r, y, r, color); // 一段"粗到成方块"的线
        return n;
    }

    // 风速 → 半羽单位（封顶 kMaxSpeed = 满羽）；满羽 = 2 个半羽单位。
    const int halfUnits = static_cast<int>(std::lround(std::min(speed, kMaxSpeed) / kHalfFeatherSpeed));
    const int full = halfUnits / 2;
    const int halfFeather = halfUnits % 2;

    const double featherLen = sizePx * 0.42; // 满羽长度
    const double featherGap = sizePx * 0.15; // 沿杆的羽毛间距
    const double skew = featherGap;          // 羽毛斜指尾端（沿杆分量）
    double pos = halfLen;                    // 从尾端(+halfLen)起，向杆头方向递减

    const auto feather = [&](const double lenScale) {
        const double rootX = x + ux * pos;
        const double rootY = y + uy * pos;
        n += writeSegmentColored(v + n, rootX, rootY, rootX + sx * featherLen * lenScale + ux * skew,
                                 rootY + sy * featherLen * lenScale + uy * skew, half, color);
    };

    for (int i = 0; i < full; ++i)
    {
        feather(1.0);
        pos -= featherGap;
    }
    if (halfFeather)
    {
        if (full == 0)
            pos -= featherGap; // 仅半羽时离尾端留一格（气象惯例）
        feather(0.5);
    }
    return n;
}

inline int WindBarbItem::drawMarks(QSGNode *clip, const int firstIndex, const QRectF &plot)
{
    // ── 取（必要时新建）逐顶点着色的几何节点 ──
    while (clip->childCount() <= firstIndex)
    {
        auto *fresh = new QSGGeometryNode;
        fresh->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0));
        fresh->setFlag(QSGNode::OwnsGeometry);
        fresh->setMaterial(new QSGVertexColorMaterial);
        fresh->setFlag(QSGNode::OwnsMaterial);
        clip->appendChildNode(fresh);
    }
    auto *node = static_cast<QSGGeometryNode *>(clip->childAtIndex(firstIndex));
    QSGGeometry *geometry = node->geometry();

    // **顶点数为 0 的节点会被批渲染器永久当成空的**（见 QuickChartItem::lineNode 的长注）——绝不给 0：
    // 没东西画时摆三个透明的重合顶点。
    const auto nothingToDraw = [&]() -> int {
        if (geometry->vertexCount() != 3)
            geometry->allocate(3);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        QSGGeometry::ColoredPoint2D *v = geometry->vertexDataAsColoredPoint2D();
        for (int i = 0; i < 3; ++i)
            v[i].set(-1.0f, -1.0f, 0, 0, 0, 0);
        node->markDirty(QSGNode::DirtyGeometry);
        return 1;
    };

    if (count_ == 0 || !heightSet_ || plot.isEmpty())
        return nothingToDraw();
    const int H = cfg_.heightBins;

    const double span = xAxis_.span();
    const double ySpan = yAxis_.span();
    if (!(span > 0.0) || !(ySpan > 0.0))
        return nothingToDraw();

    // **桶长自己调 α 算，不从参数收**（2026-09-25 用户定：函数只收原始量，派生量各自算，
    // 免得传进来的是陈的）。安全的前提是 fitAxisToGrid 已迭代到不动点——静止时 α(跨度)
    // 必然等于视口对齐的那个桶长。**务必调 gridX/gridY 而不是另写一遍 binSecFor**：
    // 「两处各算一遍会飘」那个洞，现在靠"公式只有一处"来堵。
    const auto gx = gridX(span);
    const auto gy = gridY(ySpan);
    if (!gx || !gy || !(gx->step > 0.0) || !(gy->step > 0.0))
        return nothingToDraw();
    const double binSec = gx->step;
    const auto binOf = [&](const double t) { return std::floor(t / binSec); };

    // ── 扫描列的范围 [c0, c1]：**按桶边界取，不按视口边界取**（2026-09-25 修）──────────────
    // 原来是「第一个 time ≥ xAxis_.lo 的列」。那样一来，最左那个**半截露出来的桶**，
    // 它的"首值"是由视口边界切出来的那个列，而不是这个桶真正的第一列——
    // 于是**向右拖动时，左边新露出来的风羽会一直变**：xAxis_.lo 一动，c0 就换人，
    // 那个桶的首值跟着换。右边没这个毛病纯属巧合（向前扫描，末桶的首值本来就是它的真首列）。
    //（用户 2026-09-25 实测发现并正确定位；修 bug 要修全，所以两头一起按桶切。）
    //
    // 扩到整桶之后，选中的是哪几列就**只由数据与桶长决定、与视口位置无关**——
    // 这正是当初选「桶锚绝对零点」要的那个性质，只是选列那头当时漏掉了。
    // 桶心出界的仍然不画（下面那道 mid 判断），所以扩大扫描不会多画东西。
    // 各再外扩一个桶：下面按「图元与视口交叠」收列，越界那一个桶也要画，得先扫得到。
    const double scanLo = (std::floor(xAxis_.lo / binSec) - 1.0) * binSec;
    const double scanHi = (std::floor(xAxis_.hi / binSec) + 2.0) * binSec;
    int c0 = 0;
    while (c0 < count_ && time_[slotAt(c0)] < scanLo)
        ++c0;
    int c1 = count_ - 1;
    while (c1 >= 0 && time_[slotAt(c1)] > scanHi)
        --c1;
    if (c0 > c1)
        return nothingToDraw();

    // ── 可见高度档 [v0, v1]（高度窗 = 纵轴 range；height_ 升序）──
    int v0 = 0;
    while (v0 < H && height_[v0] < yAxis_.lo)
        ++v0;
    int v1 = H - 1;
    while (v1 >= 0 && height_[v1] > yAxis_.hi)
        --v1;
    if (v0 > v1)
        return nothingToDraw();
    const int vertVisible = v1 - v0 + 1;

    // ── 分桶：两轴各算各的，桶长都是「2 的幂」且**锚在绝对零点**（2026-09-23 用户定）──────────
    // 为什么是 2 的幂（而不是像素预算直接除出来的任意值）：桶因此**嵌套**——跨一档，每桶精确
    // 裂成两桶 / 两桶精确并成一桶，显示的那批数据是上一档的细化，不重新洗牌 ⇒ 缩放丝滑。
    // 为什么锚在绝对零点（时间锚 epoch、高度锚 0 号门）：桶边界不随视口走 ⇒ **平移不抖**。
    // 取「像素宽 ≥ kBarbCellMinPx 的最小 2 的幂」⇒ 桶宽恒落在两倍带内（见 kBarbCellMinPx）。
    // 横向桶长的量纲是**秒**（不是列下标——列间隔不规则，2^k 列会让 10 小时停机和 1 分钟
    // 间隔占一样宽；秒锚在 epoch 同样完美嵌套，时间轴还是诚实的）。binSec 已在上面算好。

    // 纵向：桶长的量纲是**门**（height_ 是等差网格 ⇒ 门号即下标，1 门 = 原生分辨率 = 缩放下限）。
    // 同样由基类传进来：gy->step 是"一个桶多少米"，除以门距就是"一个桶多少门"。
    const double gateM = (H > 1) ? static_cast<double>(height_[1] - height_[0]) : 1.0;
    const double pxPerGate = std::abs(gateM) * plot.height() / ySpan;
    const int gatesPerBin = std::max(1, static_cast<int>(std::lround(gy->step / gateM)));

    // 格子 = 横桶宽 × 纵桶高，两者各算各的、**大概率不等**（如 70×90）。
    // **取较小的那条边**当正方形边长——风羽各向同性，短边放不下就是放不下。
    // 格子里 kBarbFill 归风羽、余下留白：**留缝归绘制器，分桶只管切格子。**
    // max(1.0) 只为绘图区小到放不下一整格的退化情形兜底：宁可画小也不画出格。
    // **算在选列之前**：下面判"图元与视口有没有交叠"要用到 footprint，而它只依赖桶长与绘图区，
    // 不依赖选中了哪些列，所以提上来没有循环依赖。
    const double cell = std::min(binSec * plot.width() / span, gatesPerBin * pxPerGate);
    const double footprint = std::max(1.0, cell * kBarbFill);
    const double barbSize = footprint / (2.0 * kBarbReach);

    // 图元半宽换算回数据单位：判交叠用。横纵各一份（两轴的 值/像素 比例不同）。
    const double halfX = footprint * 0.5 * span / plot.width();
    const double halfY = footprint * 0.5 * ySpan / plot.height();

    // 列按时间升序追加 ⇒ 桶号单调不减 ⇒ 一趟扫描、桶号一变就收，收到的正是该桶首值。
    // **空桶不画**：没数据就没风羽，别让插值冒充实测。
    // 收进缓冲而不是两趟各筛一次：数顶点与写顶点必须选中同一批列，分两处写就是缓冲区溢出的引信。
    // 桶号用 long long：桶长缩到 1 秒时它就是 epoch 秒，int 在 2038 年溢出。
    //
    // **判据是「图元与视口有交叠」，不是「桶心在视口内」**（2026-09-25 用户定）：
    // 原来按桶心判，于是拖动时边上那根风羽先被裁剪节点越切越少，等桶心一越界就**整根蒸发**
    // ——看着是"消失到一半后突然没了"。改成判交叠之后，越界的那根照画，由 QSGClipNode
    // 把露在外面的部分裁掉，于是**滑出去是连续的**。多画的那一两根全在裁剪区外，不占像素。
    //
    // 这条与 gridX()/snapOutward **互补、不重复**：那个管「跟随时最新一列必须看得见」
    //（把视口外扩到整桶，让桶心进来）；这条管「用户已经缩放 / 拖动过时边缘怎么消失」
    //（那种状态下我们故意不对齐视口）。删掉任何一个都会各自回归各自的毛病。
    binPick_.clear();
    long long lastBin = std::numeric_limits<long long>::min();
    for (int c = c0; c <= c1; ++c)
    {
        const double b = binOf(time_[slotAt(c)]);
        if (static_cast<long long>(b) == lastBin)
            continue;
        lastBin = static_cast<long long>(b);
        const double mid = (b + 0.5) * binSec;
        if (mid + halfX >= xAxis_.lo && mid - halfX <= xAxis_.hi)
            binPick_.push_back(c);
    }
    if (binPick_.empty())
        return nothingToDraw();

    // 纵向的桶也锚在 0 号门：第 j 桶覆盖门 [j·gatesPerBin, …)，**取首门的值、画在桶心高度**
    // ——与横向同一套办法（首值 + 规范化到桶心 + 桶心出界不画）。
    // 上下各放宽一个桶，理由同横向：交叠的那个桶要画得出来。
    const int hStart = std::max(0, (v0 / gatesPerBin - 1) * gatesPerBin);
    const int hEnd = std::min(H - 1, v1 + gatesPerBin);
    const auto midHeightOf = [&](const int binFirstGate) {
        return static_cast<double>(height_[0]) + (binFirstGate + (gatesPerBin - 1) * 0.5) * gateM;
    };

    // ── 第一趟：数顶点 ──
    int vertices = 0;
    for (const int c : binPick_)
    {
        const size_t base = static_cast<size_t>(slotAt(c)) * H;
        for (int hb = hStart; hb <= hEnd; hb += gatesPerBin)
        {
            const double midH = midHeightOf(hb);
            if (hb < 0 || midH + halfY < yAxis_.lo || midH - halfY > yAxis_.hi)
                continue;
            if (!std::isnan(speed_[base + hb]))
                vertices += barbUnits(speed_[base + hb]) * 6;
        }
    }
    if (vertices == 0)
        return nothingToDraw();

    // ── 第二趟：写顶点 ──
    if (geometry->vertexCount() != vertices)
        geometry->allocate(vertices);
    geometry->setDrawingMode(QSGGeometry::DrawTriangles);
    QSGGeometry::ColoredPoint2D *v = geometry->vertexDataAsColoredPoint2D();
    int n = 0;
    for (const int c : binPick_)
    {
        const int slot = slotAt(c);
        // **横坐标规范化**：画在**桶心时刻**，不是这一列自己的时刻——否则同桶落在两端的两列
        // 会挨在一起画，独占空间就破了（横轴不等距，下标等距 ≠ 时间等距）。
        const double x = xAxis_.toPixel((binOf(time_[slot]) + 0.5) * binSec, plot.left(), plot.right());
        const size_t base = static_cast<size_t>(slot) * H;
        for (int hb = hStart; hb <= hEnd; hb += gatesPerBin)
        {
            const double midH = midHeightOf(hb);
            if (hb < 0 || midH + halfY < yAxis_.lo || midH - halfY > yAxis_.hi)
                continue;
            const float s = speed_[base + hb];
            if (std::isnan(s))
                continue;
            const double y = yAxis_.toPixel(midH, plot.bottom(), plot.top());
            n += writeBarb(v + n, x, y, s, dir_[base + hb], barbSize);
        }
    }
    if (n != vertices) // 有退化段没写（杆长算出来近乎 0 之类），收到实际顶点数
        geometry->allocate(n > 0 ? n : 3);
    node->markDirty(QSGNode::DirtyGeometry);
    return 1;
}

// ============================================================
// WindBarbChart —— 图的 QObject 面（给 QML 用），**没有控件条了**
//
// 上层只造出来摆位、把 worker 的风廓线信号接到 appendColumn。
//
// **三个旋钮已全部删除**：
//   ·「最多风羽」2026-09-23 —— 密度不再是人填的量，由绘图区像素现推（见 kBarbFootprintMinPx）；
//   ·「时间窗」「高度范围」2026-09-24 —— 它们与滚轮缩放 / 拖动在抢同一份活。留着更糟：
//     时间窗把全幅掐成「最近 N 分钟」，于是环里明明存着 24 小时，用户拖两下就以为到头了。
// 视图怎么看归手势（滚轮缩放 / 拖动平移 / 双击复位），数据全幅归数据。**各归各的，没有第三方。**
// ============================================================
class WindBarbChart final : public QObject
{
    Q_OBJECT
    // ── QML 面：只剩绘图区一件，怎么摆归 qml/BarbView.qml ──
    Q_PROPERTY(QQuickItem *item READ item CONSTANT)
public:
    explicit WindBarbChart(const WindBarbConfig &cfg, QObject *parent = nullptr)
        : QObject(parent), barb_(new WindBarbItem(cfg))
    {
    }

    ~WindBarbChart() override { delete barb_; } // item 无 parent，本类独持

    [[nodiscard]] QQuickItem *item() const { return barb_; }

    // [主] 一轮风廓线到达（worker 信号经队列连接到此）：追加列 + 重报数据全幅。
    // 入参是本轮完成时刻的 QDateTime；时间轴以「秒数」为键，转换在此一处完成。
    void appendColumn(const QDateTime &time, const QVector<double> &height, const QVector<double> &speed,
                      const QVector<double> &dir)
    {
        barb_->appendColumn(time.toMSecsSinceEpoch() / 1000.0, height, speed, dir);
        barb_->updateExtent();
    }

private:
    WindBarbItem *barb_; // 交出即归宿主
};
