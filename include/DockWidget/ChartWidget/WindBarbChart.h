#pragma once
#include <utility>
#include "ChartThinning.h" // stepAtLeast / unitsPerBin（自由函数，不进基类）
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
//   height0_/gateM_  共享高度网格 = **0 号门的高度 + 每门高度差**（首列设定，逐列一致）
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
//   取「像素宽 ≥ kBarbCellMinPx 的最小 2^kBandExp 的幂」⇒ 桶宽恒落在 [kBarbCellMinPx, 2^kBandExp×)
//   这个**档位带**里 ⇒ 风羽尺寸随之在 [30, 120) 连续变化（kBandExp = 2 ⇒ 带宽 4 倍）。**「缩小到阈值就合并、放大到阈值就解体」不必单独写，
//   它是这个式子的结果。**
//   代价：两端必然切到半个桶 ⇒ **桶心出界就整桶不画**，否则边上永远挂半根风羽。
//
// **横向桶长的量纲是「秒」，不是「列下标」**（这是本图与 GMBAngleChart 的分水岭）：
//   列是「一次风廓线反演」，周期随云台行程 / 停稳 / 累积而变，任务停停开开还会留下大洞
//   ⇒ **下标等距 ≠ 时间等距**。2^k 列会让 10 小时停机与 1 分钟间隔占一样宽；2^k 秒锚在 epoch
//   同样完美嵌套，时间轴还是诚实的。（此前按列下标 `c += stride` 跳、却按各列真时刻画，
//   两列相隔两秒而都活过 stride 就画在同一处——那时写的「格距恒 ≥ 格距下限」**只对平均格距
//   成立、逐对是假的**，采集周期大致周期时看不出来，一停机或一缩放就现形。）
// **纵向桶长的量纲是「门」**：高度网格是等差的 ⇒ 门号即下标，1 门 = 原生分辨率 = 缩放下限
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
        speed_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins,
                      std::numeric_limits<float>::quiet_NaN());
        dir_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins, 0.0f);
    }

    // [主] 追加一列。height/speed/dir 长度须 ≥ H；首列设定共享高度网格。满则覆盖最旧列。
    // timeKey = 秒。末尾一口 dataChanged()：报全幅 + 重画，由基类统一做（调用方不必再记第二步）。
    void appendColumn(const double timeKey, const QVector<double> &height, const QVector<double> &speed,
                      const QVector<double> &dir)
    {
        const int H = cfg_.heightBins;
        if (speed.size() < H || dir.size() < H || height.size() < H)
            return; // 防御：列长不足，丢弃

        if (!heightSet_)
        {
            // **高度网格存成两个数，不存数组**（2026-09-27 用户定：实测高度恒为线性，不留退路）。
            // 从前那个 `std::vector<float> height_[H]` 其实只有三个元素有读者（[0] 作基准、
            // [1] 算门距、[H-1] 算全幅），桶心高度一直是 `height0_ + 门号·gateM_` 现算、从不查表
            // ——等差这个假设早就全盘生效了，只是隐在数组背后。现在显式。
            // 门距取**两端平均**而不是前两门之差：这样 height0_ + (H-1)·gateM_ 精确等于末门高度，
            // 端点不会因为浮点零头对不上。
            height0_ = height[0];
            gateM_ = (H > 1) ? (height[H - 1] - height[0]) / (H - 1) : 1.0;
            heightSet_ = true;
            // **纵向缩放下限 = 一个门**（HOM 150 m / CDL 60 m）：原生分辨率，再放大没有更多信息。
            // 纵向的「下标」与「距离」本来就是一回事，所以这个下限两种说法同一个数。
            if (H > 1)
                yAxis_.minSpan = std::abs(gateM_);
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
        dataChanged();
    }

protected:

    // 全部风羽 = 一个逐顶点着色的几何节点（一次 draw call）
    int drawMarks(QSGNode *clip, int firstIndex, const QRectF &plot) override;

private:
    // ── 母矩阵：**两端各外扩到整桶**（2026-09-27 立，09-28 改成现问）──────────────────
    // 界不能直接等于「最老那列到最新那列」：**风羽画在桶心、自己还有宽度**，而桶心可以比最后
    // 一个时间戳晚半个桶 ⇒ 界只到时间戳的话，**拖到最右也露不全最后一根**。外扩到整桶之后
    // 桶心离界恰好半个桶，而风羽半宽 ≤ 0.46 桶（kBarbFill / 2），够。
    //（这一条 09-25 与 09-27 两次实机撞到；80efe49 删「视口对齐格子」时把它连坐了——该死的
    // 只是"视口对齐"，"界外扩"不该死。）
    //
    // **桶长按传进来的那个区间算**（2026-09-28 用户定，推翻 09-27 那版）。09-27 为了躲反馈环，
    // 拿"全景下最坏那档桶长"当固定余量——不出 bug，但**观感差**：细缩放之后两端一直挂着一截
    // 空白。现在桶长就是这一档真正在用的那个，余量恰好半个桶。
    //
    // **不成环的理由是「一趟不迭代」**：链是 区间 → 桶长 → 界 → 钳位，走完不回头。钳位可能把
    // 区间改小，于是界"偏大了一点点"——那只是一点余量，而且**单调有界所以收敛**：
    // f(跨度)=桶长 与 g(桶长)=界 都单调不减 ⇒ 缩放到头那点上 V(k+1) = min(1.25·V(k), E(V(k)))
    // 单调不减；又 E ≤ 跨度 + 2·桶长 且 桶长 ≤ 2^kBandExp·1.25·E·kBarbCellMinPx/px
    // ⇒ **E ≤ 1.30 × 数据跨度**，两三下就停。（回头重算才是环，见 80efe49 的提交信息。）
    [[nodiscard]] std::pair<double, double> boundsX(const double lo, const double hi,
                                                   const double plotPx) const override
    {
        if (count_ <= 0 || !(hi > lo) || !(plotPx > 0.0))
            return {lo, hi}; // 没数据 / 没布局：界立不住，原样交回（applyBounds 会跳过）
        const double t0 = time_[slotAt(0)];          // 环里最老的一列
        const double t1 = time_[slotAt(count_ - 1)]; // 列按时间升序追加
        const double bin = ChartThinning::unitsPerBin(hi - lo, plotPx, kBarbCellMinPx, kBandExp);
        // 用 floor(t1/bin)+1 而不是 ceil(t1/bin)：t1 正好落在桶边界上时 ceil 交的是**这根风羽
        // 所在桶的左沿**，比桶心还早半个桶——与原 bug 一模一样，且只偶发，查起来很烦。
        const double xLo = std::floor(t0 / bin) * bin;
        const double xHi = (std::floor(t1 / bin) + 1.0) * bin;
        return {xLo, xHi > xLo ? xHi : xLo + bin}; // 只有一列时给个非零跨度，免得轴退化
    }

    // 纵向同一套，原生单位换成**门**：第 j 桶覆盖门 [j·gpb, (j+1)·gpb)、桶心在
    // 门 j·gpb + (gpb−1)/2，故桶的上下沿各离桶心半个桶。
    [[nodiscard]] std::pair<double, double> boundsY(const double lo, const double hi,
                                                   const double plotPx) const override
    {
        const int H = cfg_.heightBins;
        if (!heightSet_ || H < 1 || !(hi > lo) || !(plotPx > 0.0) || !(std::abs(gateM_) > 0.0))
            return {lo, hi};
        const int gpb = std::max(1, static_cast<int>(ChartThinning::unitsPerBin(
                                        (hi - lo) / std::abs(gateM_), plotPx, kBarbCellMinPx, kBandExp)));
        const int lastBin = (H - 1) / gpb;
        const double yLo = height0_ - 0.5 * gateM_;
        const double yHi = height0_ + ((lastBin + 1.0) * gpb - 0.5) * gateM_;
        return {yLo, yHi > yLo ? yHi : yLo + std::abs(gateM_)};
    }

    // ── 满视口下的界宽：**缩放的上限**（2026-09-28）───────────────────────────────────
    // 「满视口」= 假定视口恰等于**数据全幅**时的界。它只看数据与绘图区像素，**不看当前区间**
    // ⇒ 数据不更新时恒定 ⇒ 缩放钳位一步到位，整条链上没有回头路。
    //
    // 桶长要问两次：第一次用数据全幅，第二次用"含了外扩的全幅"——外扩本身可能把跨度顶过一条
    // 档位线。**这两问都只吃数据与像素、不吃视口**，所以它不是反馈、只是一个纯函数算两步。
    // 残余：第二次之后仍可能差一档（粗估 ~1%），表现是满视口时最外侧那根被切掉一点。
    [[nodiscard]] double fullSpanX(const double plotPx) const override
    {
        if (count_ <= 0 || !(plotPx > 0.0))
            return 0.0; // 交 0 = 不设上限（capSpan 会跳过）
        const double t0 = time_[slotAt(0)];
        const double t1 = time_[slotAt(count_ - 1)];
        const double d = t1 - t0;
        if (!(d > 0.0))
            return 0.0;
        double bin = ChartThinning::unitsPerBin(d, plotPx, kBarbCellMinPx, kBandExp);
        bin = ChartThinning::unitsPerBin(d + 2.0 * bin, plotPx, kBarbCellMinPx, kBandExp);
        return (std::floor(t1 / bin) + 1.0) * bin - std::floor(t0 / bin) * bin;
    }

    // 纵向同理，原生单位是**门**；门数固定，所以"满视口"就是整根廓线。
    [[nodiscard]] double fullSpanY(const double plotPx) const override
    {
        const int H = cfg_.heightBins;
        if (!heightSet_ || H < 1 || !(plotPx > 0.0) || !(std::abs(gateM_) > 0.0))
            return 0.0;
        int gpb = std::max(1, static_cast<int>(ChartThinning::unitsPerBin(static_cast<double>(H), plotPx,
                                                                         kBarbCellMinPx, kBandExp)));
        gpb = std::max(1, static_cast<int>(ChartThinning::unitsPerBin(H + 2.0 * gpb, plotPx, kBarbCellMinPx,
                                                                     kBandExp)));
        // 界 = 首桶下沿到末桶上沿（见 boundsY）⇒ 共 (末桶号 + 1)·gpb 个门宽。
        return static_cast<double>(((H - 1) / gpb + 1) * gpb) * std::abs(gateM_);
    }

    [[nodiscard]] int slotAt(const int logicalCol) const { return (head_ + logicalCol) % cfg_.maxColumns; }

    // ── 格宽档位：相邻两档相差 2^kBandExp 倍 ──────────────────────────────────────
    // **这是 1:2 与 1:4 的唯一区别**（用户 2026-09-25 的判断，照此收敛成一个常量）：
    // 改 kBandExp 一个数，档位间隔、像素带宽、格子数区间**全部自洽地跟着变**，别处不用动。
    //   kBandExp = 1 ⇒ 档位 2 的幂，格子像素边长落在 [cellMin, 2·cellMin)，跨档频繁但幅度小
    //   kBandExp = 2 ⇒ 档位 4 的幂，落在 [cellMin, 4·cellMin)，跨档减半但一次 4 合 1
    // 代价：带宽越大，风羽尺寸在带内的摆幅越大（1:4 时 30~120 px），两轴独立取档时
    // 格子长宽比最坏也差这么多。
    static constexpr int kBandExp = 2;

    // 桶长两处都走公用的 `ChartThinning::unitsPerBin(单位数, 像素, 最小px, 幂次)`
    // （2026-09-27 搬出去，理由见 ChartThinning.h 的头注）。本类只管交自己的两个常量。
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
    //   · 独占正方形在档位带内是 30~120 px ⇒ 杆长 18.75~75 ⇒ **d 恒 ≥ 2.6 px**；
    //   · 也就是说**带的下端已经低于「数清六根」那条线**，落在「分辨得出两根」这一档。
    //   · 换来的是风羽密度 ×4（两个方向各 ×2）。
    // **嫌糊就调大这个数，嫌稀就调小**，60 是原来的值、40 是折中。别去动 kBarbReach 或羽毛几何。
    static constexpr double kBarbFootprintMinPx = 30.0;

    // 留缝**按比例**不按绝对像素（用户 2026-09-23）：缩放时缝跟着一起放大，观感才稳；
    // 给绝对值的话放大后风羽涨、缝不涨，看着就挤。格子里 kBarbFill 归风羽，余下均分到四周。
    // **这不是「独占空间 + 间距」两个约束，是一个**：分桶只管切格子，格子里怎么留白归绘制器。
    // 2026-09-25 由 0.85 提到 0.92（用户："提高占比，间距减小一些"）：留白从 15% 收到 8%。
    static constexpr double kBarbFill = 0.92;

    // 桶的像素边长下限 = 独占正方形下限 / 占比。桶宽取「≥ 此值的最小 2^kBandExp 的幂」⇒ 实际恒落在
    // [kBarbCellMinPx, 2^kBandExp·kBarbCellMinPx) 这个**档位带**里 ⇒ 风羽尺寸随之在 [30, 120) 连续变化（kBandExp = 2 ⇒ 带宽 4 倍）。
    // 「缩小到阈值就合并、放大到阈值就解体」不必单独写，它是这个式子的结果。
    static constexpr double kBarbCellMinPx = kBarbFootprintMinPx / kBarbFill; // ≈ 32.6

    WindBarbConfig cfg_;

    std::vector<double> time_;  // W
    std::vector<float> speed_;  // W*H
    std::vector<float> dir_;    // W*H（度）
    int head_ = 0;
    int count_ = 0;
    // 高度网格：**两个数，不是数组**（等差，见 appendColumn 里那段）。
    double height0_ = 0.0; // 0 号门的高度（米）
    double gateM_ = 1.0;   // 每门的高度差（米），可正可负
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

    // 桶长按**当前视口**现算。视口不对齐格子（2026-09-25 用户定：那个约束没必要，绘制本来
    // 就支持半截风羽），所以两端那格被裁掉一部分是正常的，交给裁剪节点收拾。
    const double binSec = ChartThinning::unitsPerBin(span, plot.width(), kBarbCellMinPx, kBandExp); // 单位 = 秒
    const auto binOf = [&](const double t) { return std::floor(t / binSec); };

    // ── 选列：**每桶留首列**，由公用的 ChartThinning::thinIrregular 做 ─────────────────
    // **按桶边界取、不按视口边界取**（2026-09-25 修）。原来是「第一个 time ≥ xAxis_.lo 的列」，
    // 那样最左那个半截露出来的桶，它的"首值"是被视口边界切出来的那一列 ⇒ **向右拖动时左边
    // 新露出来的风羽会一直变**（xAxis_.lo 一动 c0 就换人）。按桶切之后，选中哪几列
    // **只由数据与桶长决定、与视口位置无关** —— 这正是「桶锚绝对零点」要买的性质。
    // 视口外的列由 thinIrregular 钳进左右两个哑桶，下面那道交叠判据会把它们筛掉。
    ChartThinning::thinIrregular(
        count_, [&](const int c) { return time_[slotAt(c)]; }, xAxis_.lo, xAxis_.hi, binSec, 1, binPick_);

    // ── 分桶：两轴各算各的，桶长都是「2 的幂」且**锚在绝对零点**（2026-09-23 用户定）──────────
    // 为什么是 2 的幂（而不是像素预算直接除出来的任意值）：桶因此**嵌套**——跨一档，每桶精确
    // 裂成两桶 / 两桶精确并成一桶，显示的那批数据是上一档的细化，不重新洗牌 ⇒ 缩放丝滑。
    // 为什么锚在绝对零点（时间锚 epoch、高度锚 0 号门）：桶边界不随视口走 ⇒ **平移不抖**。
    // 取「像素宽 ≥ kBarbCellMinPx 的最小 2^kBandExp 的幂」⇒ 桶宽恒落在档位带内（见 kBarbCellMinPx）。
    // 横向桶长的量纲是**秒**（不是列下标——列间隔不规则，2^k 列会让 10 小时停机和 1 分钟
    // 间隔占一样宽；秒锚在 epoch 同样完美嵌套，时间轴还是诚实的）。binSec 已在上面算好。

    // 纵向：桶长的量纲是**门**（高度网格等差 ⇒ 门号即下标，1 门 = 原生分辨率 = 缩放下限）。
    const double pxPerGate = std::abs(gateM_) * plot.height() / ySpan;
    // 与横向同一个式子，只是原生单位换成**门**：视口里有 ySpan/gateM 个门。
    // **max(1, …) 在这儿不在 stepAtLeast 里**：「门不可再分」是本轴的量纲知识，不是那个函数的
    //（横向的秒就可以分到 0.125 s）。少了它，桶长取 0 会让下面的 `hb += gatesPerBin` 死循环。
    const int gatesPerBin = std::max(
        1, static_cast<int>(ChartThinning::unitsPerBin(ySpan / std::abs(gateM_), plot.height(), kBarbCellMinPx,
                                                       kBandExp)));
    // 选门：**规整序列**（位置 = height0_ + k·gateM_）⇒ 不必逐个比高度，两个下标算出来就完了。
    //（2026-09-27 换掉原先那两行 `while (height_[v0] < yAxis_.lo) ++v0;` —— 同一个函数里
    //  门距已经假设了等差，那两行又当它不等差，自相矛盾。数组本身同日删除。）
    const ChartThinning::Range gates =
        ChartThinning::thinRegular(height0_, gateM_, H, yAxis_.lo, yAxis_.hi, gatesPerBin);
    if (gates.first > gates.last)
        return nothingToDraw();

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
    // **视口从不对齐格子**（2026-09-25 用户定：那个约束没必要，因为这里本来就支持画半截）。
    // 于是两端那格被裁掉一部分是常态——它换来的是缩放严格跟鼠标、平移严格跟手。
    // **交叠判据：图元与视口有没有交叠，不是桶心在不在视口内**（2026-09-25 用户定）。
    // 原来按桶心判，拖动时边上那根先被裁剪节点越切越少、桶心一越界就**整根蒸发**，看着是
    // "消失到一半后突然没了"。改判交叠之后越界那根照画，由 QSGClipNode 裁掉露在外面的部分，
    // 于是**滑出去是连续的**。多画的一两根全在裁剪区外，不占像素。
    // **视口从不对齐格子**（09-25 用户定：那个约束没必要，这里本来就支持画半截），所以两端那格
    // 被裁掉一部分是常态 —— 它换来的是缩放严格跟鼠标、平移严格跟手。
    binPick_.erase(std::remove_if(binPick_.begin(), binPick_.end(),
                                  [&](const int c) {
                                      const double mid = (binOf(time_[slotAt(c)]) + 0.5) * binSec;
                                      return mid + halfX < xAxis_.lo || mid - halfX > xAxis_.hi;
                                  }),
                   binPick_.end());
    if (binPick_.empty())
        return nothingToDraw();

    // 纵向的桶也锚在 0 号门：第 j 桶覆盖门 [j·gatesPerBin, …)，**取首门的值、画在桶心高度**
    // ——与横向同一套办法（首值 + 规范化到桶心 + 桶心出界不画）。
    // 上下各放宽一个桶，理由同横向：交叠的那个桶要画得出来。
    const int hStart = gates.first;
    const int hEnd = gates.last;
    const auto midHeightOf = [&](const int binFirstGate) {
        return height0_ + (binFirstGate + (gatesPerBin - 1) * 0.5) * gateM_;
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
    Q_ASSERT(n == vertices); // 两趟的计数必须一字不差：writeSegmentColored 恒写 6，barbUnits 与 writeBarb 分支一一对上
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
    }

private:
    WindBarbItem *barb_; // 交出即归宿主
};
