#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>
#include <QColor>
#include <QDateTime>
#include <QObject>
#include <QQuickItem>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <QVector>

#include "Params/ParamForLineEdit.h"
#include "Params/RangeForSlider.h"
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
// 只剩"别糊成一团"这一个理由——所以判据也跟着换成了**纯可读性的**（见下 kBarbFootprintPx）。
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
// **横轴不等距，所以抽稀必须分桶**（2026-09-23 用户指出）。这是本图与 GMBAngleChart 的分水岭：
//   列是「一次风廓线反演」，周期随云台行程 / 停稳 / 累积而变，任务停停开开还会留下大洞
//   ⇒ **下标等距 ≠ 时间等距**。此前按列下标 `c += stride` 跳、却按各列真时刻画，
//   两列相隔两秒而都活过 stride 就画在同一处 —— 那时注释里那条「格距恒 ≥ kBarbCellPx」
//   **只对平均格距成立、逐对是假的**（采集周期大致周期时看不出来，一停机或一缩放就现形）。
//   四步（用户定）：① 按时间分桶 ② 桶内取**首值**（不平均——风向的算术平均是错的，
//   350° 与 10° 会平均出 180°；真要平均得走向量平均，那是气象惯例问题，等问过再说）
//   ③ 风羽用**桶的时刻**而非自己的时刻 ⇒ 横坐标规范化 ④ 绘图。
//   桶宽 = kBarbCellPx / 绘图区宽 × 当前时间跨度（实现里等价写成 跨度 / 桶数，桶数向下取整）。
//   **空桶不画**：没数据就没风羽，别让插值冒充实测。
//   纵轴是首列设定的等差高度网格，**按下标跳是对的**——不规则的只有横轴，别两头一起改。
//
// 独占空间模型：数据点 = 杆中点（旋转原点），风羽绕它转一圈扫出一个圆（半径 = 最远伸展 =
//   kBarbReach × 杆长），取其外接正方形为「要求独占空间」，相邻不得干涉。
//   格距 = 独占正方形 + 空隙 = kBarbFootprintPx + kBarbGapPx = kBarbCellPx；
//   规范化之后横向格距 = 宽 / 桶数 ≥ kBarbCellPx（桶数向下取整保证），纵向同理
//   ⇒ **相邻风羽的像素间距逐对 ≥ kBarbCellPx**（空桶只会让间距更大）
//   ⇒ 独占正方形恒能给足、空隙恒 ≥ kBarbGapPx。**两条都是算得出来的，不是但愿如此。**
//   杆长 = 独占正方形 / (2·kBarbReach)（各向同性、与风向无关）。
//   **风羽尺寸因此是个常数**，不随缩放变——放大只会画得更密，不会画得更大（一根 60 px 的风羽
//   已经完全可读，涨到 200 px 只是丑）。
//
// **桶边界锚在视口上**（从 xAxis_.lo 起算）：将来上了平移，桶会跟着视口滑、选中的列会换，
//   看着像风羽在抖。真碍眼再升级成「锚在绝对时刻」——档位直接复用 ChartAxis::ticks 的 kLadder，
//   取像素宽 ≥ kBarbCellPx 的最小一档，风羽就与时间网格线对齐了。**本块整体可换，无沉没成本。**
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
        time_.assign(cfg_.maxColumns, 0.0);
        height_.assign(cfg_.heightBins, 0.0f);
        speed_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins,
                      std::numeric_limits<float>::quiet_NaN());
        dir_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins, 0.0f);
    }

    // [主] 追加一列。height/speed/dir 长度须 ≥ H；首列设定共享高度网格。满则覆盖最旧列。
    // timeKey = 秒。不重画——窗口随后由 setWindow 一并推下来。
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

    // [主] 设窗口 + 重画。参数全由上层（WindBarbChart 读参数）传入，本类不缓存、不回报。
    // 时间窗 = 最近 timeWinMin 分钟，跟最新一列走（故数据到了也要重设）；高度窗 = [heightLo, heightHi]。
    // **抽稀不在这儿**：它由绘图区像素现推（见 drawExtra），不是参数。
    void setWindow(const int timeWinMin, const int heightLo, const int heightHi)
    {
        if (count_ > 0)
        {
            const double hi = time_[slotAt(count_ - 1)]; // 列按时间升序追加
            const double lo = std::max(time_[slotAt(0)], hi - static_cast<double>(std::max(1, timeWinMin)) * 60.0);
            xAxis_.lo = lo;
            xAxis_.hi = hi > lo ? hi : lo + 1.0; // 只有一列时给个非零跨度，免得轴退化
        }
        if (heightHi > heightLo)
        {
            yAxis_.lo = heightLo;
            yAxis_.hi = heightHi;
        }
        refresh();
    }

protected:
    // 全部风羽 = 一个逐顶点着色的几何节点（一次 draw call）
    int drawExtra(QSGNode *clip, int firstIndex, const QRectF &plot) override;

private:
    [[nodiscard]] int slotAt(const int logicalCol) const { return (head_ + logicalCol) % cfg_.maxColumns; }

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

    // ── 可读性判据：一根风羽该占多大（2026-09-23 定，用户裁定「独占空间 + 不重叠」两条都要）──
    // 约束不是"整体看得见"，是**相邻两根羽毛要能分开**——那是最先糊掉的地方。推导：
    //   羽毛与杆的夹角 = atan(featherLen / skew) = atan(0.42 / 0.15) ≈ 70°，沿杆间距 0.15·杆长
    //   ⇒ 相邻羽毛的**垂直**间隔 d = 0.15·sin70°·杆长 ≈ 0.141·杆长。
    //   判据取「一眼数清六根」而非「勉强能分辨两根」：1.4 px 的线要留出舒服的空隙 ⇒ d ≥ 5 px
    //   ⇒ 杆长 ≥ 35.5 px ⇒ 独占正方形 = 2·kBarbReach·杆长 ≥ 56.7 ⇒ 取 60。
    // **写死的是结论，推导留在这儿：嫌稀就调那个 5 px，别直接改 60**（同 4/2/24 三阈值的办法）。
    static constexpr double kBarbFootprintPx = 60.0;                     // 一根风羽独占的正方形边长
    static constexpr double kBarbGapPx = 5.0;                            // 相邻两个正方形之间必留的空隙
    static constexpr double kBarbCellPx = kBarbFootprintPx + kBarbGapPx; // 格距 = 65

    WindBarbConfig cfg_;

    std::vector<double> time_;  // W
    std::vector<float> height_; // H
    std::vector<float> speed_;  // W*H
    std::vector<float> dir_;    // W*H（度）
    int head_ = 0;
    int count_ = 0;
    bool heightSet_ = false;

    // 本帧选中的列（每桶首值）。只在 drawExtra 里用，clear() 复用容量、帧内不分配。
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

inline int WindBarbItem::drawExtra(QSGNode *clip, const int firstIndex, const QRectF &plot)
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

    // ── 可见列 [c0, c1]（时间窗 = 横轴 range）──
    int c0 = 0;
    while (c0 < count_ && time_[slotAt(c0)] < xAxis_.lo)
        ++c0;
    int c1 = count_ - 1;
    while (c1 >= 0 && time_[slotAt(c1)] > xAxis_.hi)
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

    // ── 横向抽稀 = 按**时间**分桶取首值，并把横坐标规范化到桶心（2026-09-23，用户定）────────
    // 桶宽由像素预算定：桶数 = 绘图区宽 / kBarbCellPx **向下取整** ⇒ 每桶像素宽恒 ≥ kBarbCellPx。
    const double span = xAxis_.span();
    if (!(span > 0.0))
        return nothingToDraw();
    const int binCount = std::max(1, static_cast<int>(plot.width() / kBarbCellPx));
    const double binSec = span / binCount; // 桶的量纲是时间
    const auto binOf = [&](const double t) {
        return std::clamp(static_cast<int>((t - xAxis_.lo) / binSec), 0, binCount - 1);
    };

    // 列按时间升序追加 ⇒ 桶号单调不减 ⇒ 一趟扫描、桶号一变就收，收到的正是该桶首值。
    // **空桶不画**：没数据就没风羽，别让插值冒充实测。
    // 收进缓冲而不是两趟各筛一次：数顶点与写顶点必须选中同一批列，分两处写就是缓冲区溢出的引信。
    binPick_.clear();
    for (int c = c0, lastBin = -1; c <= c1; ++c)
    {
        const int b = binOf(time_[slotAt(c)]);
        if (b == lastBin)
            continue;
        lastBin = b;
        binPick_.push_back(c);
    }
    if (binPick_.empty())
        return nothingToDraw();

    // 纵轴是**等差**网格（首列设定的高度档），所以这一头按下标跳是对的——不规则的只有横轴。
    const int maxVert = std::max(1, static_cast<int>(plot.height() / kBarbCellPx));
    const int strideH = std::max(1, (vertVisible + maxVert - 1) / maxVert);
    const int shownV = (vertVisible + strideH - 1) / strideH;

    // 横向格距 = 宽/桶数 ≥ kBarbCellPx（桶数向下取整保证），纵向同理 ⇒ **相邻风羽的像素间距逐对
    // ≥ kBarbCellPx**，不再只是平均意义上成立（横坐标不规范化时那条是假的，见类注）。
    // min() 只为**绘图区小到放不下一整格**的退化情形兜底：宁可画小也不画出格。
    const double cell = std::min(plot.width() / binCount, plot.height() / std::max(1, shownV));
    const double footprint = std::max(1.0, std::min(cell - kBarbGapPx, kBarbFootprintPx));
    const double barbSize = footprint / (2.0 * kBarbReach);

    // ── 第一趟：数顶点 ──
    int vertices = 0;
    for (const int c : binPick_)
    {
        const size_t base = static_cast<size_t>(slotAt(c)) * H;
        for (int h = v0; h <= v1; h += strideH)
            if (!std::isnan(speed_[base + h]))
                vertices += barbUnits(speed_[base + h]) * 6;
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
        const double binMid = xAxis_.lo + (binOf(time_[slot]) + 0.5) * binSec;
        const double x = xAxis_.toPixel(binMid, plot.left(), plot.right());
        const size_t base = static_cast<size_t>(slot) * H;
        for (int h = v0; h <= v1; h += strideH)
        {
            const float s = speed_[base + h];
            if (std::isnan(s))
                continue;
            const double y = yAxis_.toPixel(height_[h], plot.bottom(), plot.top());
            n += writeBarb(v + n, x, y, s, dir_[base + h], barbSize);
        }
    }
    if (n != vertices) // 有退化段没写（杆长算出来近乎 0 之类），收到实际顶点数
        geometry->allocate(n > 0 ? n : 3);
    node->markDirty(QSGNode::DirtyGeometry);
    return 1;
}

// ============================================================
// WindBarbChart —— 图 + 底部控件条（自包含绘图模块，形同 Wind2DChart / VTK3DBase）
//
// 图 + 两个窗口参数。**自持参数**，ctor 内自连并推一次初始窗口。
// 上层只造出来摆位、把 worker 的风廓线信号接到 appendColumn。
//
// **「最多风羽」旋钮已于 2026-09-23 删除**：密度不再是人填的量，由绘图区像素现推
//（见 WindBarbItem 的 kBarbFootprintPx）。剩下这两个是纯视图窗口，将来上了滚轮缩放还会再删。
// ============================================================
class WindBarbChart final : public QObject
{
    Q_OBJECT
    // ── QML 面（2026-09-21）：绘图区 + 两个窗口参数交出去，怎么摆归 qml/BarbView.qml ──
    Q_PROPERTY(QQuickItem *item READ item CONSTANT)
    Q_PROPERTY(QObject *timeWindow READ timeWindowParam CONSTANT)
    Q_PROPERTY(QObject *height READ heightParam CONSTANT)
public:
    WindBarbChart(const WindBarbConfig &cfg, int heightMax, const std::function<void(const QString &)> &m,
                  QObject *parent = nullptr);

    ~WindBarbChart() override { delete barb_; } // item 无 parent，本类独持

    [[nodiscard]] QQuickItem *item() const { return barb_; }
    [[nodiscard]] QObject *timeWindowParam() { return &timeMin_; }
    [[nodiscard]] QObject *heightParam() { return &height_; }

    // [主] 一轮风廓线到达（worker 信号经队列连接到此）：追加列 + 按当前参数重设窗口（时间窗跟最新一列走）。
    // 入参是本轮完成时刻的 QDateTime；时间轴以「秒数」为键，转换在此一处完成。
    void appendColumn(const QDateTime &time, const QVector<double> &height, const QVector<double> &speed,
                      const QVector<double> &dir)
    {
        barb_->appendColumn(time.toMSecsSinceEpoch() / 1000.0, height, speed, dir);
        applyWindow();
    }

private:
    // 读当前参数 → 设图的窗口。窗口真源只参数一份，图不留副本、不回报 →
    // 结构上无 图→控制 的反向边，杜绝「数据改范围→触发重绘→再改范围」的环。
    // 各控件信号（valueEdited / rangeEdited）→ 无参槽；receiver=this → 析构自动断连。
    void applyWindow() { barb_->setWindow(timeMin_.value(), height_.lower(), height_.upper()); }

    IntParamForLineEdit timeMin_;
    IntRangeForSlider height_;
    WindBarbItem *barb_; // 交出即归宿主
};

// ============================================================
// WindBarbChart —— inline 实现（header-only）
// ============================================================

inline WindBarbChart::WindBarbChart(const WindBarbConfig &cfg, const int heightMax,
                                    const std::function<void(const QString &)> &m, QObject *parent)
    : QObject(parent),
      timeMin_("时间窗（最近分钟）", 1440, 1, 1440, m),
      height_("高度范围（米）", 0, heightMax, 0, heightMax, m),
      barb_(new WindBarbItem(cfg))
{
    connect(&timeMin_, &IntParamForLineEdit::valueEdited, this, &WindBarbChart::applyWindow);
    connect(&height_, &IntRangeForSlider::rangeEdited, this, &WindBarbChart::applyWindow);
    applyWindow(); // 初始按当前参数立好窗口
}
