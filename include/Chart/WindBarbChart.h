#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>
#include <QColor>
#include <QDateTime>
#include <QObject>
#include <QQuickItem>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <QVector>

#include "Chart/Base/ChartThinning.h" // thinIrregular / thinRegular
#include "Chart/Base/ChartTicks.h"    // clock / decimal
#include "Chart/Base/QuickChartItem.h"

// ============================================================
// WindBarbChart.h —— 风羽图（时间 × 高度，每格一根风羽）
//
// 画布那层的活（轴、刻度线、网格、边框、缩放、拖动、主题）全在底座 QuickChartItem。
// 本文件只管三件：存数据、报界与刻度、把风羽吐成顶点。
//
// ── 数据 ─────────────────────────────────────────────────────────────────────────
// 一次风廓线反演 = 一列 = 一个时刻 + 这一轮的高度网格 + H 根风羽（风速、风向）。
// **每个元信息各自一条环**（数组），同一个槽号指同一列：
//   time_        [W]    每列时刻（秒）
//   hMin_/hMax_  [W]    每列的高度网格：0 号门（最低）与末门（最高）的高度；等差，中间现算
//   speed_/dir_  [W*H]  行优先 [槽*H + 门]；风向是气象"来向"（度，真北顺时针）
//   head_/count_        环形：head 指最旧列，满则新列覆盖最旧、head 前移
// · **高度网格每列一份**：官邸给的门距是**斜距**，高度 = 斜距 × sin(高度角)，而高度角是那一轮
//   云台的**实测值**——轮与轮之间本来就差零点几度，换了高度角的任务更是差一成以上。
//   它是运行期的量，不是设备常量。
// · **不做成「列对象的环」**：H 是官邸运行期给的，列对象里那串风羽就得另开堆；分开存之后，
//   纵向数据范围是对两条数组各取一次最值，一列的风羽是 speed_/dir_ 里连续的一段。
// · 投喂：worker 发风廓线信号 → 官邸接到 WindBarbChart::appendColumn（GUI 线程）→ 本类。
//   环只有 GUI 线程写；渲染线程在 updatePaintNode 里读，那时 GUI 线程是阻塞的。
//
// ── 抽稀：两根轴同一套 ───────────────────────────────────────────────────────────────
// 抽稀只为**别糊成一团**——全部风羽是一个几何节点、一次 draw call，几万根也不是性能问题。
// 所以密度没有旋钮：先定一根风羽最少占多少像素（kBarbFootprintMinPx），再由绘图区尺寸现推
// 能画几根。
//
// 四步，横向（位置 = 秒）与纵向（位置 = 米）一字不差：
//   ① 位置落进桶  ② 每桶取**首值**  ③ 画在**桶心**  ④ 空桶不画
//   · **首值，不平均**：风向的算术平均是错的（350° 与 10° 平均出 180°）；改走向量平均的话，
//     向量平均风速与标量平均风速的物理含义又不同，属气象惯例，要问过师兄才能定。
//     首值是唯一不必先回答这个问题的选法。
//   · **画在桶心，不画在自己的位置**：横向各列的时刻不等距，纵向各列的高度网格对不齐——
//     规整化正是靠「落进同一个桶的画在同一处」完成的，独占空间也才立得住。
//   · **空桶不画**：没数据就没风羽，别让插值冒充实测。
//
// 桶长是 **2 的幂、锚在绝对零点、所有列共用**（时间锚 epoch，高度锚 0 米）：
//   · 2 的幂 ⇒ 桶**嵌套**：跨一档，每桶精确裂成两桶 / 两桶精确并成一桶，新画面是旧画面的细化，
//     不重新洗牌 ⇒ 缩放丝滑。（每轴各自 2 合 1；两轴同时跨档才是 4 合 1。）
//   · 锚零点 ⇒ **平移不抖**：桶边界不随视口走，选中哪几列、哪几门与视口位置无关。
//   · 取「像素宽 ≥ kBarbCellMinPx 的最小 2^kBandExp 次幂」⇒ 桶的像素宽恒落在一个**档位带**里
//     （见 kBandExp / kBarbCellMinPx）。「缩小到阈值就合并、放大到阈值就解体」不必单独写，
//     它是这个式子的结果。
//   · 桶长的单位是**位置的单位**（秒、米），不是「几列」「几门」：列的间隔不规则（任务停停开开
//     会留下大洞，按列数分桶会让十小时的停机与一分钟的间隔占一样宽），门的高度差每列不同。
//
// 界 = 数据范围外扩到整桶：风羽画在桶心、自己还有宽度，界只到数据端点的话最外侧那根露不全。
// **横轴的数据范围不足设计窗时向前补足到设计窗、锚在最新列**（2026-10-13 用户定"数据不够窗宽时补足为最长窗"）：
// 界的跨度于是恒 ≥ 设计窗。没有这一道，只有一列时数据范围是零宽，界 = 含它的那一个桶，而桶长随视口跨度走
// （桶 ≈ 跨度 / 40）——每钳一次视口就缩成上一次的几十分之一，几次重钳或滚轮之后横轴退化成一个时刻、再也放不开。
// 两根轴都**不设缩放下限**：两根风羽在时间上、高度上能挨多近，事先不知道。
//
// 已知的观感代价：纵向放大到桶比门小、且门高差不是桶长的整数倍时，行距不均匀
// （门高差 145 m、桶 64 m ⇒ 128 / 128 / 128 / 192 米循环）。这是公共桶的固有性质。
//
// ── 独占空间 ─────────────────────────────────────────────────────────────────────
// 数据点 = 杆中点（旋转原点）。风羽绕它转一圈扫出一个圆（半径 = kBarbReach × 杆长），
// 取其外接正方形为「独占空间」，相邻不得干涉。
//   · 两轴各算各的桶长 ⇒ 格子大概率不是正方（如 70×90）；**取较小的那条边**当正方形边长——
//     风羽各向同性，短边放不下就是放不下。
//   · **留缝按比例**（kBarbFill），不按绝对像素：缩放时缝跟着一起放大，观感才稳。
//   · 留缝归绘制器、分桶只管切格子——「独占空间」与「不重叠」是同一个约束，不是两个。
//
// ── 渲染 ─────────────────────────────────────────────────────────────────────────
// 风速 → 羽毛分解：满羽 kFullFeatherSpeed、半羽 kHalfFeatherSpeed，≥ kMaxSpeed 即满羽 6 根并封顶；
// 颜色蓝 → 红随风速升高，≥ kMaxSpeed 恒红。**师兄的档位表若有出入，只改这三个常量。**
// 颜色逐根不同，所以用逐顶点着色（QSGVertexColorMaterial），用不了底座的单色节点。
// 粗线自己摊成三角形（RHI 下线宽恒按 1）。
// ============================================================

struct WindBarbConfig
{
    int heightBins;    // H：每列的门数（官邸给，各列相同）
    int maxColumns;    // W：最大列数（时间窗容量），满则环形覆盖最旧
    double windowSec;  // 设计时间窗（秒）：没数据时横轴从此刻追溯这么宽
    double maxHeightM; // 设计最大高度（m）= 门数 × 门距：没数据时纵轴 0～它
};

// ============================================================
// WindBarbItem —— 图本体（自绘 item）
// ============================================================
class WindBarbItem final : public QuickChartItem
{
    Q_OBJECT
public:
    // 格子政策（一根风羽的独占方块下限、档位带宽）交给基类，此后本类只问 binX / binY。
    explicit WindBarbItem(const WindBarbConfig &cfg) : QuickChartItem(kBarbCellMinPx, kBandExp), cfg_(cfg)
    {
        xAxis_.title = QStringLiteral("时间");
        yAxis_.title = QStringLiteral("高度 (m)");
        // 没数据时按**设计最大值**占位（10-09 用户定）：横轴从此刻追溯一个设计窗、纵轴 0～设计最大高度。这是本图
        // 唯一读墙钟的地方，且只在没数据时——数据一到界只看数据（boundsX / boundsY）。布局之前直写区间，同角度图。
        const auto [lo, hi] = designWindow();
        xAxis_.lo = lo;
        xAxis_.hi = hi;
        yAxis_.lo = 0.0;
        yAxis_.hi = cfg_.maxHeightM;
        // 缩放走过渡动画（基类 glideToView，三张图同一套、没有开关），用户实看后定。桶长跨档那一下风羽成对并起来，
        // 确实是硬切；但坐标轴本身是连续滑的，绝大部分视觉变化是渐变，跨档只是其中一瞬。
        // ⚠ 别拿「跨档是硬切」当理由去关它：整个画面一步跳过去更糟。
        time_.assign(cfg_.maxColumns, 0.0);
        hMin_.assign(cfg_.maxColumns, 0.0);
        hMax_.assign(cfg_.maxColumns, 0.0);
        speed_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins,
                      std::numeric_limits<float>::quiet_NaN());
        dir_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins, 0.0f);
    }

    // [主] 追加一列。height/speed/dir 长度须 ≥ H。满则覆盖最旧列。
    // height = 这一轮各门（中心）的高度：等差、**0 号门最低**。本类只记两端，中间现算。
    // timeKey = 秒。末尾一口 dataChanged()：重问界 + 重画，由基类统一做（调用方不必再记第二步）。
    void appendColumn(const double timeKey, const QVector<double> &height, const QVector<double> &speed,
                      const QVector<double> &dir)
    {
        const int H = cfg_.heightBins;
        if (speed.size() < H || dir.size() < H || height.size() < H)
            return; // 防御：列长不足，丢弃
        // 高度必须有限、且自下而上。不满足（高度角 ≤ 0，或上游交来的是倒序）这一列就摆不到高度轴上，
        // 整列不收——收进来只会把纵向数据范围带歪。
        const double low = height[0];
        const double high = height[H - 1];
        if (!std::isfinite(low) || !std::isfinite(high) || (H > 1 && !(high > low)))
            return;

        int slot;
        if (count_ < cfg_.maxColumns)
            slot = (head_ + count_++) % cfg_.maxColumns; // 未满，尾部追加
        else
        {
            slot = head_;                          // 满，覆盖最旧列
            head_ = (head_ + 1) % cfg_.maxColumns; // head 前移
        }
        time_[slot] = timeKey;
        hMin_[slot] = low;
        hMax_[slot] = high;
        const size_t base = static_cast<size_t>(slot) * H;
        for (int h = 0; h < H; ++h)
        {
            speed_[base + h] = static_cast<float>(speed[h]);
            dir_[base + h] = static_cast<float>(dir[h]);
        }
        dataChanged();
    }

protected:
    // 全部风羽 = 一个逐顶点着色的几何节点（一次 draw call）
    int drawMarks(QSGNode *clip, int firstIndex, const QRectF &plot) override;

private:
    // ── 界：数据范围外扩到整桶，两根轴都走基类的共用口 ──────────────────────────────────
    // 为什么要外扩：风羽画在桶心、自己还有宽度，而桶心可以比最后一个数据点靠外半个桶——界只到
    // 数据端点的话，拖到头也露不全最外侧那根。外扩之后桶心离界恰好半个桶，而风羽半宽 ≤ 0.46 桶
    // （kBarbFill / 2），够。
    // 桶长按**传进来的那个区间**算：用的就是这一档真正在画的桶长，余量恰好半个桶。
    // 没布局时界立不住，原样交回；没数据时交设计最大值（横轴从此刻追溯设计窗、纵轴 0～设计最大高度）；
    // 横轴有数据但不足设计窗时，从最新列向前补足到设计窗（见文件头注）。
    [[nodiscard]] std::pair<double, double> boundsX(const double lo, const double hi) const override
    {
        if (!(hi > lo))
            return {lo, hi};
        if (count_ <= 0)
            return designWindow();
        const auto [first, last] = extentX();
        return bucketedX(first, last, hi - lo);
    }
    [[nodiscard]] std::pair<double, double> boundsY(const double lo, const double hi) const override
    {
        if (!(hi > lo))
            return {lo, hi};
        if (count_ <= 0)
            return {0.0, cfg_.maxHeightM};
        return bucketedY(lowest(), highest(), hi - lo);
    }
    // 没数据时的占位区间：从此刻追溯一个设计窗（epoch 秒，与数据同单位）。
    [[nodiscard]] std::pair<double, double> designWindow() const
    {
        const double now = QDateTime::currentMSecsSinceEpoch() / 1000.0;
        return {now - cfg_.windowSec, now};
    }

    // ── 满视口下的界宽：缩放的上限 ───────────────────────────────────────────────────
    // 「满视口」= 假定视口恰等于**数据全幅**时的界。它只看数据与绘图区像素、**不看当前区间**
    // ⇒ 数据不更新时恒定 ⇒ 缩放钳位一步到位。交 0 = 不设上限（capSpan 会跳过）。
    [[nodiscard]] double fullSpanX() const override
    {
        if (count_ <= 0)
            return cfg_.windowSec; // 没数据：缩放上限就是设计窗
        const auto [first, last] = extentX();
        return bucketedFullSpanX(first, last);
    }
    // 横轴的数据范围：最旧列 … 最新列；不足设计窗就从最新列向前补足（界与缩放上限都按它算，两处同一口径）。
    // **调用前须 count_ > 0。**
    [[nodiscard]] std::pair<double, double> extentX() const
    {
        const double last = time_[slotAt(count_ - 1)];
        return {std::min(time_[slotAt(0)], last - cfg_.windowSec), last};
    }
    [[nodiscard]] double fullSpanY() const override
    {
        return count_ <= 0 ? cfg_.maxHeightM : bucketedFullSpanY(lowest(), highest());
    }

    // 环里的纵向数据范围：各列最低门里最低的、最高门里最高的。**调用前须 count_ > 0。**
    // 有效槽恒是物理下标 [0, count_)（未满时 head_ = 0；满了就是全部），所以不必按环序走，
    // 对数组直接取最值——每个元信息各自一条数组，买的就是这个。
    [[nodiscard]] double lowest() const { return *std::min_element(hMin_.cbegin(), hMin_.cbegin() + count_); }
    [[nodiscard]] double highest() const { return *std::max_element(hMax_.cbegin(), hMax_.cbegin() + count_); }

    // 刻度。两根轴的视口单位就是要显示的量：横轴 epoch 秒走钟表阶梯，纵轴米走十进制阶梯。
    [[nodiscard]] QList<AxisText> ticksX(const double lo, const double hi, const int target) const override
    {
        return ChartTicks::clock(lo, hi, target);
    }
    [[nodiscard]] QList<AxisText> ticksY(const double lo, const double hi, const int target) const override
    {
        return ChartTicks::decimal(lo, hi, target);
    }

    // 环序下标（0 = 最旧）→ 物理槽号
    [[nodiscard]] int slotAt(const int logicalCol) const { return (head_ + logicalCol) % cfg_.maxColumns; }

    // ── 档位带宽：相邻两档相差 2^kBandExp 倍 ─────────────────────────────────────────
    // 改这一个数，档位间隔、像素带宽、格子数区间**全部自洽地跟着变**，别处不用动：
    //   kBandExp = 1 ⇒ 档位 2 的幂，格子像素边长落在 [cellMin, 2·cellMin)，跨档频繁但幅度小
    //   kBandExp = 2 ⇒ 档位 4 的幂，落在 [cellMin, 4·cellMin)，跨档减半但一次 4 合 1
    // 代价：带宽越大，风羽尺寸在带内的摆幅越大（1:4 时 30~120 px），两轴独立取档时
    // 格子长宽比最坏也差这么多。
    static constexpr int kBandExp = 2;

    // 一根风羽要几个「段」（杆 + 羽毛 / 静风标记），每段 6 个顶点。先数后写，两趟。
    [[nodiscard]] static int barbUnits(double speed);
    // 写一根风羽，返回写入的顶点数
    static int writeBarb(QSGGeometry::ColoredPoint2D *v, double x, double y, double speed, double dirDeg,
                         double sizePx);
    // 一段粗线 = 两个三角形（6 顶点），逐顶点同色
    static int writeSegmentColored(QSGGeometry::ColoredPoint2D *v, double x0, double y0, double x1, double y1,
                                   double half, const QColor &color);
    [[nodiscard]] static QColor colorForSpeed(double speed);

    static constexpr double kMaxSpeed = 24.0;        // ≥此：满羽 + 恒红（6 根满羽 = 24/4）
    static constexpr double kFullFeatherSpeed = 4.0; // 一根满羽代表的风速 (m/s)
    static constexpr double kHalfFeatherSpeed = 2.0; // 一根半羽代表的风速 (m/s)
    // 风羽绕数据点(=杆中点)旋转的最远伸展 / 杆长：尾端满羽 tip 距中点 sqrt((L/2+skew)²+featherLen²)，
    // skew=0.15L、featherLen=0.42L → ≈0.77L；取 0.8 留点余量。独占正方形边长 = 2·kBarbReach·杆长。
    static constexpr double kBarbReach = 0.8;
    static constexpr double kBarbLineWidth = 1.4; // 风羽线宽（像素）

    // ── 可读性判据：一根风羽至少占多大 ─────────────────────────────────────────────────
    // 约束不是"整体看得见"，是**相邻两根羽毛要能分开**——那是最先糊掉的地方。
    //   羽毛与杆的夹角 = atan(featherLen / skew) = atan(0.42 / 0.15) ≈ 70°，沿杆间距 0.15·杆长
    //   ⇒ 相邻羽毛的**垂直**间隔 d = 0.15·sin70°·杆长 ≈ 0.141·杆长。
    //   d ≥ 5 px 能「一眼数清六根」，d ≥ 3 px 才只是「勉强分辨两根」。
    // **30 是用户看实机画面定的**（视觉判断，以看得见的人为准）。它意味着：
    //   · 独占正方形在档位带内是 30~120 px ⇒ 杆长 18.75~75 ⇒ d 恒 ≥ 2.6 px；
    //   · 带的下端低于「数清六根」那条线，落在「分辨得出两根」这一档——换来的是风羽密度。
    // **嫌糊就调大这个数，嫌稀就调小。** 别去动 kBarbReach 或羽毛几何。
    static constexpr double kBarbFootprintMinPx = 30.0;

    // 格子里归风羽的比例，余下均分到四周当留白（0.92 是用户定的：留白 8%）。
    // 按比例而不按绝对像素：缩放时缝跟着一起放大；给绝对值的话放大后风羽涨、缝不涨，看着就挤。
    static constexpr double kBarbFill = 0.92;

    // 桶的像素边长下限 = 独占正方形下限 / 占比。它与 kBandExp 一起在 ctor 里交给基类当格子政策。
    static constexpr double kBarbCellMinPx = kBarbFootprintMinPx / kBarbFill; // ≈ 32.6

    WindBarbConfig cfg_;

    // 每个元信息各自一条环，同一个槽号指同一列（见文件头「数据」）。
    std::vector<double> time_; // W    每列时刻（秒）
    std::vector<double> hMin_; // W    每列 0 号门（最低）的高度（米）
    std::vector<double> hMax_; // W    每列末门（最高）的高度（米）
    std::vector<float> speed_; // W*H  行优先 [槽*H + 门]
    std::vector<float> dir_;   // W*H（度）
    int head_ = 0;
    int count_ = 0;

    // 本帧选中的列 / 当前这一列选中的门（都是每桶首值）。只在 drawMarks 里用，clear() 复用容量、
    // 帧内不分配。渲染线程碰，但 updatePaintNode 期间 GUI 线程是阻塞的，与 time_/speed_ 同一口径。
    std::vector<int> binPick_;
    std::vector<int> gatePick_;
};

// ============================================================
// WindBarbItem —— inline 实现
// ============================================================

inline QColor WindBarbItem::colorForSpeed(const double speed)
{
    // 蓝→红随风速升高：hue 240(蓝)→0(红) over [0, kMaxSpeed]，过青/绿/黄/橙；≥kMaxSpeed 恒红。
    const double t = std::clamp(speed / kMaxSpeed, 0.0, 1.0);
    return QColor::fromHsvF(static_cast<float>((240.0 / 360.0) * (1.0 - t)), 0.85f, 0.95f);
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
    // 退化段也占满六个顶点（零面积，画不出东西）。理由与 QuickChartItem::writeSegment 同一条：
    // 返 0 会逼调用方写完再 allocate 收口，而 allocate 丢弃已写数据 —— 整批风羽当场变乱码。
    if (len < 1e-6f)
    {
        const auto r0 = static_cast<uchar>(color.red());
        const auto g0 = static_cast<uchar>(color.green());
        const auto b0 = static_cast<uchar>(color.blue());
        for (int i = 0; i < 6; ++i)
            v[i].set(ax, ay, r0, g0, b0, 255);
        return 6;
    }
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

// 一根风羽 = 杆 + 若干羽毛（或静风标记），每样都是一段粗线。
inline int WindBarbItem::writeBarb(QSGGeometry::ColoredPoint2D *v, const double x, const double y,
                                   const double speed, const double dirDeg, const double sizePx)
{
    const QColor color = colorForSpeed(speed);
    const double half = kBarbLineWidth / 2.0;
    int n = 0;

    // dirDeg = 气象"风的来向"(真北顺时针)。杆指向上风端；屏幕 y 向下 → 角度 (90-dir)、sin 取负。
    const double th = (90.0 - dirDeg) * std::numbers::pi / 180.0;
    const double ux = std::cos(th), uy = -std::sin(th); // 杆方向（杆头 → 上风端/尾端）
    const double sx = -uy, sy = ux;                     // 羽毛伸出方向（杆的一侧）

    // 旋转原点 = 数据点 = 杆中点：杆头(无羽)、尾端(有羽)各朝相反方向伸出半根 sizePx，
    // 使 0°/90° 等各朝向的风羽都以数据点居中、同列对齐。
    const double halfLen = sizePx * 0.5;
    n += writeSegmentColored(v + n, x - ux * halfLen, y - uy * halfLen, x + ux * halfLen, y + uy * halfLen, half,
                             color);

    // 静风：小方块，无羽毛（几何直出画不了圆；这个尺寸下与小空心圈看着一样）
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
    // 取（必要时新建）逐顶点着色的几何节点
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

    if (count_ == 0 || plot.isEmpty())
        return nothingToDraw();
    const int H = cfg_.heightBins;

    const double span = xAxis_.span();
    const double ySpan = yAxis_.span();
    if (!(span > 0.0) || !(ySpan > 0.0))
        return nothingToDraw();

    // 桶长按**当前视口**现算，两轴各算各的（规则见文件头「抽稀」）。视口不对齐格子，两端那格被
    // 裁掉一部分是常态，交给裁剪节点收拾——换来的是缩放严格跟鼠标、平移严格跟手。
    const double binSec = binX(span); // 视口单位 = 秒
    const double binM = binY(ySpan);  // 视口单位 = 米
    const auto timeBinOf = [&](const double t) { return std::floor(t / binSec); };

    // 选列：每桶留首列。**按桶边界取、不按视口边界取**——选中哪几列只由数据与桶长决定，与视口
    // 位置无关（按视口边界取的话，拖动时最边上那个半截桶的"首列"会随视口一直换人）。
    // 视口外的列被钳进左右两个哑桶，下面那道交叠判据会把它们筛掉。
    ChartThinning::thinIrregular(
        count_, [&](const int c) { return time_[slotAt(c)]; }, xAxis_.lo, xAxis_.hi, binSec, 1, binPick_);

    // 一根风羽的尺寸：格子取两轴中较小的那条边，其中 kBarbFill 归风羽（见文件头「独占空间」）。
    // max(1.0) 只为绘图区小到放不下一整格的退化情形兜底：宁可画小也不画出格。
    const double cell = std::min(binSec * plot.width() / span, binM * plot.height() / ySpan);
    const double footprint = std::max(1.0, cell * kBarbFill);
    const double barbSize = footprint / (2.0 * kBarbReach);

    // 图元半宽换算回视口单位：判交叠用。横纵各一份（两轴的 值/像素 比例不同）。
    const double halfX = footprint * 0.5 * span / plot.width();
    const double halfY = footprint * 0.5 * ySpan / plot.height();

    // **判据是「图元与视口有交叠」，不是「桶心在视口内」**：按桶心判的话，拖动时边上那根先被裁剪
    // 节点越切越少、桶心一越界就整根蒸发；判交叠则越界的那根照画，由 QSGClipNode 裁掉露在外面的
    // 部分，滑出去是连续的。多画的那一两根全在裁剪区外，不占像素。
    binPick_.erase(std::remove_if(binPick_.begin(), binPick_.end(),
                                  [&](const int c) {
                                      const double mid = (timeBinOf(time_[slotAt(c)]) + 0.5) * binSec;
                                      return mid + halfX < xAxis_.lo || mid - halfX > xAxis_.hi;
                                  }),
                   binPick_.end());
    if (binPick_.empty())
        return nothingToDraw();

    // ── 把这一帧要画的风羽逐根走一遍 ─────────────────────────────────────────────────
    // 数顶点与写顶点**共用这一个遍历**：两趟必须选中同一批风羽，筛选各写一遍就是缓冲区溢出的引信。
    // 每一列：横向画在桶心时刻；纵向把这一列的各门（规整序列：第 k 门在 low + k·gate）落进公共的
    // 高度桶，每桶取首门的值、画在桶心高度。
    const auto eachBarb = [&](auto &&visit) {
        for (const int c : binPick_)
        {
            const int slot = slotAt(c);
            const double x =
                xAxis_.toPixel((timeBinOf(time_[slot]) + 0.5) * binSec, plot.left(), plot.right());
            const double low = hMin_[slot];
            const double gate = H > 1 ? (hMax_[slot] - low) / (H - 1) : 1.0; // 这一列的门高差
            ChartThinning::thinRegular(low, gate, H, yAxis_.lo, yAxis_.hi, binM, gatePick_);
            const size_t base = static_cast<size_t>(slot) * H;
            for (const int k : gatePick_)
            {
                const float s = speed_[base + k];
                if (std::isnan(s))
                    continue; // 桶里的首门没有值：这一格不画（不往后找，理由同"首值"）
                const double mid = (std::floor((low + k * gate) / binM) + 0.5) * binM;
                if (mid + halfY < yAxis_.lo || mid - halfY > yAxis_.hi)
                    continue;
                visit(x, yAxis_.toPixel(mid, plot.bottom(), plot.top()), s, dir_[base + k]);
            }
        }
    };

    // 第一趟：数顶点
    int vertices = 0;
    eachBarb([&](double, double, const float s, float) { vertices += barbUnits(s) * 6; });
    if (vertices == 0)
        return nothingToDraw();

    // 第二趟：写顶点
    if (geometry->vertexCount() != vertices)
        geometry->allocate(vertices);
    geometry->setDrawingMode(QSGGeometry::DrawTriangles);
    QSGGeometry::ColoredPoint2D *v = geometry->vertexDataAsColoredPoint2D();
    int n = 0;
    eachBarb([&](const double x, const double y, const float s, const float dir) {
        n += writeBarb(v + n, x, y, s, dir, barbSize);
    });
    Q_ASSERT(n == vertices); // 两趟的计数必须一字不差：writeSegmentColored 恒写 6，barbUnits 与 writeBarb 分支一一对上
    node->markDirty(QSGNode::DirtyGeometry);
    return 1;
}

// ============================================================
// WindBarbChart —— 图的 QObject 面（给 QML 用）
//
// 上层只把它造出来摆位、把 worker 的风廓线信号接到 appendColumn。
// **没有控件条**：密度由绘图区像素现推（见 kBarbFootprintMinPx）；视图怎么看归手势（滚轮缩放 /
// 拖动平移 / 双击复位），数据全幅归数据。时间窗、高度范围这类旋钮与手势抢同一份活，还会把全幅
// 掐短——环里明明存着 24 小时，用户拖两下就以为到头了。
// ============================================================
class WindBarbChart final : public QObject
{
    Q_OBJECT
    // QML 面：只有绘图区一件，怎么摆归 WindBarbView.qml
    Q_PROPERTY(QQuickItem *item READ item CONSTANT)
public:
    explicit WindBarbChart(const WindBarbConfig &cfg, QObject *parent = nullptr)
        : QObject(parent), barb_(new WindBarbItem(cfg))
    {
    }

    ~WindBarbChart() override { delete barb_; } // item 无 parent，本类独持

    [[nodiscard]] QQuickItem *item() const { return barb_; }

    // [主] 一轮风廓线到达（worker 信号经队列连接到此）。
    // 入参是本轮完成时刻的 QDateTime；时间轴的视口单位是 epoch 秒，转换在此一处完成。
    void appendColumn(const QDateTime &time, const QVector<double> &height, const QVector<double> &speed,
                      const QVector<double> &dir)
    {
        barb_->appendColumn(time.toMSecsSinceEpoch() / 1000.0, height, speed, dir);
    }

private:
    WindBarbItem *barb_; // 交出即归宿主
};
