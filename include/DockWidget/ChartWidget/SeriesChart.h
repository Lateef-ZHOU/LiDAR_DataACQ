#pragma once
#include <cmath>
#include <QColor>
#include <QList>
#include <QPainter>
#include <QPointF>
#include <optional>
#include <QSGGeometryNode>
#include <QString>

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
//   · 数据更新 —— **子类全包**，完了经 setDataExtent* / setUserRange* 报范围。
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

    // ── 折线：每段两个三角形；NaN 或出了纵轴范围的点直接断开 ──
    // 粗线必须自己摊成三角形（RHI 下 glLineWidth 恒按 1），**不做接头**——采样密、线又细，
    // 缺角看不见。每条曲线一个节点，故返回 series_.size()。
    // 折线是连续轴，没有网格 —— 两个 grid 形参收下不用（基类会传空）。
    int drawMarks(QSGNode *clip, const int firstIndex, const QRectF &r, const std::optional<AxisGrid> &,
                  const std::optional<AxisGrid> &) override
    {
        const auto half = static_cast<float>(lineWidth_ / 2.0);
        // **只判数据有效性，不判在不在视口内**（2026-09-25 修）。
        // 原来还要求 p.y() 落在 [yAxis_.lo, yAxis_.hi] 内，于是只要线段**有一端**出了纵轴范围，
        // 整段就不画——曲线在出界和回界处各断一次，看着是莫名其妙的断点，而不是被边界切断。
        // 正确做法是照画，让 QSGClipNode 把露在外面的部分裁掉（风羽图那边同日也改成了判交叠）。
        // NaN 仍然要判：那是"这一拍没有值"，与"值在视野外"是两回事，前者必须断开。
        const auto usable = [](const QPointF &p) { return !std::isnan(p.x()) && !std::isnan(p.y()); };

        for (int s = 0; s < series_.size(); ++s)
        {
            const QList<QPointF> &pts = series_[s].points;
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
                if (n != segments * 6)
                    node->geometry()->allocate(n); // 有退化段没写，收到实际顶点数
            }
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return static_cast<int>(series_.size());
    }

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
