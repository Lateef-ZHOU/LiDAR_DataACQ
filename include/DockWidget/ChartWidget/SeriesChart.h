#pragma once
#include <algorithm>
#include <cmath>
#include <QColor>
#include <QList>
#include <QPainter>
#include <QPointF>
#include <optional>
#include <QSGGeometryNode>
#include <QString>

#include "ChartThinning.h"
#include "QuickChartItem.h"

// ============================================================
// SeriesChart.h —— **折线族**：把若干条折线画在画布上。
//
// 2026-09-25 从 QuickChartItem 里分出来（用户裁定：「底座不碰 Series 和自定义图元，
// 它只收抽象图元，然后在此基础上再写 SeriesChart 和 WindBarbChart」）。
//
// 分之前，折线是底座的**内置图元**：`QList<Series> series_` 住在 QuickChartItem 里，
// 连文字层的图例都直接去读 `owner_->series()`。于是底座知道「折线」这个具体图元，
// 而风羽图一点用不上它（实测：风羽图对 series_ 的引用数 = 0，却直读 xAxis_/yAxis_ 25 次）。
// 那就是**一个具体图元被误当成了公共设施**。
//
// 分之后是三层，边界一句话说得清：
//   QuickChartItem —— 画布与导航：轴 / 网格 / 边框 / 悬停线 / 缩放 / 拖动 / 文字层。
//                      **不知道自己画的是什么**，只开两个口：drawMarks（吐顶点）、
//                      paintMarkLabels（吐字），外加 hoverProbe（"这个坐标上你有什么值"）。
//   SeriesChart    —— 折线族：持点列、画折线、画图例。GMBAngleChart / Wind2DPanel 继承它。
//   WindBarbItem   —— 自绘族：持环形矩阵、画风羽。与本类**平级**，互不认识。
//
// 三条流的方向（各不相同，且都是有意的）：
//   · 交互（滚轮 / 拖动 / 双击）—— **基类全包，不经虚函数**。滚轮就是滚轮，与画什么无关。
//   · 数据更新 —— 子类改自己的数据，改完**只调基类一口 `dataChanged(…)`**，全幅变了就当
//     参数一并报上来；基类自己重画。（2026-09-27 由"子类全包、完了自己报范围自己 refresh"
//     改成这样：那个方向把"漏刷 = 静默不动"这个失败留在了每个子类手里。同日全幅也由回调
//     虚函数改成传参——虚函数的默认空实现同样是静默失败，参数则少一个就编不过。）
//   · 绘制 —— **基类驱动**，经 drawMarks / paintMarkLabels 让子类补自己的那部分。
// ============================================================
class SeriesChart : public QuickChartItem
{
    Q_OBJECT
public:
    // 一条曲线：名字（图例用）、颜色、数据坐标下的点列。NaN 值的点自动断开。
    struct Series
    {
        QString name;
        QColor color;
        QList<QPointF> points;
    };

    explicit SeriesChart(QQuickItem *parent = nullptr) : QuickChartItem(parent) {}

protected:
    QList<Series> series_;
    double lineWidth_ = 1.5;

    // 这一点画不画得出来：**只判数据有效性，不判在不在视口内**（2026-09-25 修）。
    // 原来还要求 y 落在纵轴范围内，于是只要线段**有一端**出了范围整段就不画——曲线在出界和回界处
    // 各断一次，看着是莫名其妙的断点。正确做法是照画，让 QSGClipNode 把露在外面的部分裁掉。
    // NaN 仍要判：那是"这一拍没有值"，与"值在视野外"是两回事，前者必须断开。
    [[nodiscard]] static bool usable(const QPointF &p) { return !std::isnan(p.x()) && !std::isnan(p.y()); }

    // ── 折线：每段两个三角形 ──
    // 粗线必须自己摊成三角形（RHI 下 glLineWidth 恒按 1），**不做接头**——采样密、线又细，
    // 缺角看不见。每条曲线一个节点，故返回 series_.size()。
    // **顶点数一次算准、写完不再改**：`writeSegment` 恒写 6 个顶点（退化段写六个重合点），
    // 所以这里不需要、也**绝不能**在写完之后 `allocate` 收口——那会把刚写好的顶点全丢掉。
    int drawMarks(QSGNode *clip, const int firstIndex, const QRectF &r) override
    {
        const auto half = static_cast<float>(lineWidth_ / 2.0);
        for (int s = 0; s < series_.size(); ++s)
        {
            const QList<QPointF> &pts = thinned(series_[s].points, r);
            int segments = 0;
            for (int i = 1; i < pts.size(); ++i)
                if (usable(pts[i - 1]) && usable(pts[i]))
                    ++segments;
            auto *node = lineNode(clip, firstIndex + s, series_[s].color, segments * 6, QSGGeometry::DrawTriangles);
            if (segments > 0)
            {
                QSGGeometry::Point2D *v = node->geometry()->vertexDataAsPoint2D();
                int n = 0;
                for (int i = 1; i < pts.size(); ++i)
                {
                    if (!usable(pts[i - 1]) || !usable(pts[i]))
                        continue;
                    const QPointF a(xAxis_.toPixel(pts[i - 1].x(), r.left(), r.right()),
                                    yAxis_.toPixel(pts[i - 1].y(), r.bottom(), r.top()));
                    const QPointF b(xAxis_.toPixel(pts[i].x(), r.left(), r.right()),
                                    yAxis_.toPixel(pts[i].y(), r.bottom(), r.top()));
                    n += writeSegment(v + n, a, b, half);
                }
            }
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return static_cast<int>(series_.size());
    }

private:
    // ── 抽稀（2026-09-25 立；09-27 两改）──────────────────────────────────────────
    // **每帧的一次投影，不是对数据的变换**：原始点列一个不动，放大回去全都在。
    //
    // 起因：云台常态灶的 0.5 s 节拍随「判到位换时间模型」一起删了，铭辰 100 Hz 的回显原样进图，
    // 2 分钟窗 × 4 条曲线 ≈ 9.6 万点，每帧重建全部顶点，渲染线程跟不上。
    //
    // 做法：**一个桶留两点——桶内的首与末**。首末保证桶与桶之间接得上；中间那些点横向挤在
    // 一两个像素里，删掉不影响接续。
    //
    // **桶长 = 2 的幂，锚在绝对零点**（2026-09-27 第二改，与风羽图统一，公式共用
    // `ChartThinning::unitsPerBin`）。原先是「恰好 1 像素、锚在视口 lo」，改掉买到两样：
    //   · **平移不抖**：桶边界不随视口走 ⇒ 每个桶选中的是哪两点与视口位置无关。原先边界跟着
    //     `lo` 滑，平移时每桶的代表点一直在换人，折线有 ≤1 px 的微颤。
    //   · **三处抽稀收敛成一个式子**：横向折线 / 横向风羽 / 纵向风羽，只差「每桶取几个」
    //     这一个旋钮，而它的语义清清楚楚——**图元各自独立 ⇒ 取 1；图元要连成线 ⇒ 取 2**。
    //   代价：桶长落在 [1 px, 2 px) 而不是恰好 1 px，最多两个像素合成一段弦。点数反而不增
    //   （桶 ≥ 1 px ⇒ 桶数 ≤ 像素数），上界仍是 2×像素数。
    //
    // **为什么不是 M4（首 / 末 / 最高 / 最低）**（2026-09-27 用户裁定，原先实现的是 M4）：
    //   最高最低那两点买的是「桶内若发生大幅来回，包络不丢」。而在这条数据链上，能产生那种
    //   来回的只有**设备出错**——云台正常运动在一个桶（≈86 ms）里最多走 3.4°，摆出去再回来
    //   够不着；纵轴 0~360° 铺在 ~900 px 上，1 px = 0.4°，更小的摆动本来就是亚像素。
    //   所以那两点实际保的是"设备给了坏数据"。**用户定：默认周边设备正常。**
    //   把"揪设备毛病"做进常态绘制路径，是让代码长期内耗去防一个不该常态存在的东西；真要查，
    //   放大一档就行——抽稀是投影，放大之后每一个原始采样都在那儿。设备真有毛病，该修的是设备。
    //   （代价明码：**桶内的单次野值会被这条弦吞掉**，全景下看不见。这是有意接受的。）
    //
    // **前提：x 沿点列单调**（桶的到访顺序 = 数组顺序），否则合并同桶会把不相邻的点揉到一起。
    // 所以先验一遍再抽，不单调就原样交回。风速 / CNR 剖面图正是不单调的那种（x 是风速，点列按
    // 高度排）；它一门一点、远在阈值之下本来就走不到这儿，但判据写在**数据**上，不写在
    // "我知道今天谁会用"上。
    const QList<QPointF> &thinned(const QList<QPointF> &pts, const QRectF &r)
    {
        constexpr int kPerBin = 2;          // 首 / 末
        constexpr double kCellMinPx = 1.0;  // 一个桶至少占一个像素
        constexpr int kBandExp = 1;         // 档位带 [1 px, 2 px)
        const double plotPx = r.width();
        const double span = xAxis_.hi - xAxis_.lo;
        if (!(plotPx > 0.0) || !(span > 0.0) || pts.size() <= kPerBin * static_cast<int>(plotPx))
            return pts; // 本来就稀，白算
        for (int i = 1; i < pts.size(); ++i)
            if (pts[i].x() < pts[i - 1].x())
                return pts; // x 不单调：不能按桶合并

        const double binWidth = ChartThinning::unitsPerBin(span, plotPx, kCellMinPx, kBandExp);
        // 视口外的点全钳进左右各一个哑桶：这样"进视口前的最后一点"与"出视口后的第一点"自然
        // 被留下（线从边上接进来），不必为边界另写分支。多留的几点在裁剪区外，画不出来。
        // **桶号是绝对的**（x/binWidth，锚零点），epoch 秒除以 0.125 能到 1.4e10 —— 用 double
        // 装：2^53 以内整数精确，而 int32 装不下。
        const double binLo = std::floor(xAxis_.lo / binWidth) - 1.0;
        const double binHi = std::floor(xAxis_.hi / binWidth) + 1.0;

        pick_.clear();
        pick_.reserve(kPerBin * static_cast<int>(plotPx) + 8);
        double bin = 0.0;
        bool inBin = false;
        int firstI = -1, lastI = -1;
        const auto flush = [&] {
            if (firstI < 0)
                return;
            pick_.append(pts[firstI]);
            if (lastI != firstI) // 桶里只有一个点时首末重合
                pick_.append(pts[lastI]);
            firstI = lastI = -1;
        };
        for (int i = 0; i < pts.size(); ++i)
        {
            const QPointF &p = pts[i];
            if (!usable(p))
            {
                // 断点：本桶先收口，再放一个 NaN 进去把线断开。**连着的 NaN 只留一个**——
                // 反解常年够不着时世界角整列都是 NaN，一个一个放进来就等于没抽。
                flush();
                if (!pick_.isEmpty() && usable(pick_.constLast()))
                    pick_.append(p);
                inBin = false;
                continue;
            }
            const double b = std::clamp(std::floor(p.x() / binWidth), binLo, binHi);
            if (!inBin || b != bin)
            {
                flush();
                bin = b;
                inBin = true;
            }
            if (firstI < 0)
                firstI = i;
            lastI = i;
        }
        flush();
        return pick_;
    }

    QList<QPointF> pick_; // [主] 抽稀的落点，每条曲线画完即复用（与风羽图的 binPick_ 同形）

protected:
    // ── 图例（绘图区右上角）──
    // 只有一条曲线时不画——轴标题已经说清是什么了。
    void paintMarkLabels(QPainter *painter, const QRectF &r) const override
    {
        if (series_.size() <= 1)
            return;
        const QFontMetricsF metrics(painter->font());
        double legendWidth = 0.0;
        for (const auto &s : series_)
            legendWidth = std::max(legendWidth, metrics.horizontalAdvance(s.name));

        const QColor fg = foreground();
        const QColor bg = background();
        const QRectF box(r.right() - legendWidth - 34.0, r.top() + 6.0, legendWidth + 28.0,
                         series_.size() * 16.0 + 8.0);
        painter->fillRect(box, QColor(bg.red(), bg.green(), bg.blue(), 200));
        painter->setPen(QPen(fg, 1));
        painter->drawRect(box);
        for (int i = 0; i < series_.size(); ++i)
        {
            const double y = box.top() + 4.0 + i * 16.0;
            painter->fillRect(QRectF(box.left() + 5.0, y + 6.0, 14.0, 3.0), series_[i].color);
            painter->setPen(fg);
            painter->drawText(QRectF(box.left() + 23.0, y, legendWidth + 2.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter,
                              series_[i].name);
        }
    }
};
