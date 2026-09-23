#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <QColor>
#include <QDateTime>
#include <QFont>
#include <QFontMetricsF>
#include <QList>
#include <QPainter>
#include <QPalette>
#include <QMouseEvent>
#include <QPointF>
#include <QQuickItem>
#include <QQuickPaintedItem>
#include <QRectF>
#include <QWheelEvent>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QSGNode>
#include <QString>
#include <QStringList>

// ============================================================
// QuickChartItem.h —— 2D 图表的共用底座（Qt Quick 场景图自绘，取代 QCustomPlot）
//
// **为什么自绘**（2026-09-20 定案，2026-09-23 重核并重排理由；见记忆 project-qml-migration）。
// 三条，按硬度排：
//
// ① **许可证**（最硬的一条，之前漏写了）：本机文档 Docs/Qt-6.11.2/qtgraphs/graphs-2d.html 原话是
//   「Qt Graphs | **Commercial or GPLv3**」——**没有 LGPL 这一档**。QtQuick 本体是 LGPLv3、动态链接可闭源；
//   QtGraphs 不行——一旦对外分发（conveying），就要按 GPLv3 交出**整个程序**的对应源码，并附带专利授权。
//   而 QCustomPlot **同样是 GPLv3**：我们刚把那颗雷拆出去，不要立马装回来。
// ② **QCP 进不了 QML**：只有 QWidget、没有 QQuickItem，外壳一 QML 化它就只能当 widget 岛。
//   （QtCharts 的 QML `ChartView` 同病：它是 `QQuickPaintedItem` 派生，CPU 画完再传纹理。）
// ③ **风羽图那种自定义图元**：此条 6.11 后已不能再写成「装不下」——QtGraphs 6.11 新增了
//   `CustomSeries`，装得下；但它的 `delegate` 是 `QQmlComponent`，**一个数据点一个 QQuickItem 实例**，
//   风羽图满库 345 万根的量级撑不住（`QXYSeries.pointDelegate` 同理）。
//
// ① 就足以否决；②③ 只是说明即便买了商业授权也还得自己写。结论不变：轴 / 刻度 / 网格 / 映射
// 这套反正要写一遍 ⇒ 写完给三张 2D 图共用。
// **GraphsView 确实有一样我们没有**：内置缩放 / 平移 / 框选（zoomStyle / panStyle / zoomAreaEnabled）——
// 那是真缺口，得自己补，不是「不需要」。
//
// 本文件三件：
//   · ChartAxis       —— 值↔像素映射 + nice-number 取刻度 + 刻度文字（线性轴 / 时间轴两种）。纯数据。
//   · ChartLabelLayer —— 文字层（QQuickPaintedItem）：刻度文字、轴标题、图例、悬停读数。
//                        **只在范围 / 数据 / 悬停变化时重画**，不随帧刷——文字用 QPainter 最省事，
//                        密集曲线才值得走几何节点。
//   · QuickChartItem  —— 几何层（QQuickItem）：网格、边框、各条曲线、悬停竖线，全在 QSGGeometryNode 里。
//
// **线宽**：RHI 下 glLineWidth 一律按 1 处理，粗线必须自己摊成三角形。故曲线走 DrawTriangles，
// 每段两个三角形；**不做接头**——采样密、线又细，缺角看不见。网格 / 边框这类 1 px 线仍走 DrawLines。
// 抗锯齿靠**窗口 surface 的多重采样**：2026-09-22 外壳全迁 QML 之后没有 QQuickWidget 了，
// 改在 main 里给 QSurfaceFormat 的默认值设 samples（见 src/LiDAR_DataACQ.cpp）。
//
// **主题**：QQuickItem 没有调色板，颜色由宿主按 QPalette 推进来（setColors）。
//
// **不可见不画、可见补画，两头都不用自己写**（2026-09-20 实测坐实，别再加 stale_ 了）：
// 不可见时 Qt 不来画；隐藏期间调 update() 的脏标记由场景图留着，重新可见时补渲染一次。
//（2026-09-20 是在 QQuickWidget 上实测的；2026-09-22 外壳迁 QML 后改成 StackLayout 藏起非当前页，
// 脏标记那一半是场景图自己的事、不随宿主变，但**这一条没有在新形态下重测过**。）对照实验：隐藏 → 换数据 → 切回来抓帧，与"可见状态下正常重画"的帧
// **像素完全一致**（差异 0.0000%），与旧数据那帧差 0.80%。
// （VTK 那张图不享这个待遇——Render() 是我们自己调的，故 VTK3DBase 里有显式的 stale_ + showEvent。）
// ============================================================

// ------------------------------------------------------------
// ChartAxis —— 一根轴：范围 + 标题 + 是不是时间轴
// ------------------------------------------------------------
struct ChartAxis
{
    double lo = 0.0; // 当前**显示**的范围（视口）
    double hi = 1.0;

    // ── 缩放的两道界（2026-09-23）──────────────────────────────────────────────
    // loLimit/hiLimit = **数据全幅**，缩不出去（用户说的"每张图都有个最大的矩形窗口"）；
    // minSpan = 放大到此为止（0 = 只受下面那道数值保险约束）。
    // 全幅由子类经 QuickChartItem::setExtentX/Y 报上来，**不要直写 lo/hi**——那会把用户
    // 缩放的结果冲掉（「一个量两个写者」，见 setExtentX 处的长注）。
    double loLimit = 0.0;
    double hiLimit = 1.0;
    double minSpan = 0.0;

    QString title;
    bool timeAxis = false; // true: lo/hi 是 epoch 秒，刻度按时间阶梯取、文字是 HH:mm:ss

    [[nodiscard]] double span() const { return hi - lo; }
    [[nodiscard]] double limitSpan() const { return hiLimit - loLimit; }

    // 只平移、不改跨度地推回界内。前提：跨度已 ≤ 全幅。
    void slideIntoLimits()
    {
        const double s = span();
        if (lo < loLimit)
        {
            lo = loLimit;
            hi = lo + s;
        }
        if (hi > hiLimit)
        {
            hi = hiLimit;
            lo = hi - s;
        }
    }

    // 以 anchor（**数据坐标**）为锚缩放：factor < 1 放大（跨度变小）。锚点在视口里的相对位置不变，
    // 所以"鼠标指着哪儿就以哪儿为中心缩放"是这一行 `t` 的结果，不用另写。
    void zoomAt(const double anchor, const double factor)
    {
        const double full = limitSpan();
        const double cur = span();
        if (!(full > 0.0) || !(cur > 0.0) || !std::isfinite(factor))
            return;
        double s = cur * factor;
        if (minSpan > 0.0)
            s = std::max(s, std::min(minSpan, full));
        s = std::min(s, full);
        s = std::max(s, full * 1e-6); // 数值保险：不是设计选择，只为挡住跨度塌成 0
        const double t = (anchor - lo) / cur;
        lo = anchor - t * s;
        hi = lo + s;
        slideIntoLimits();
    }

    // 平移视口（跨度不变）。用户动作，所以推回界内。
    void panBy(const double delta)
    {
        if (!std::isfinite(delta) || delta == 0.0)
            return;
        lo += delta;
        hi += delta;
        slideIntoLimits();
    }

    // 数据全幅变了。跟随中就把视口一并拉到全幅；**否则只挪界，一个字都不碰视口**。
    //
    // 这里**不调 slideIntoLimits()**，是 2026-09-24 修掉的一个 bug：原来调了，于是
    // 数据一更新（时间窗往前爬、老数据掉出环形缓冲）就把用户的视口推着走，用户想盯住
    // 一段过去的数据都盯不住，拖动更是被顶回来。那等于**范围的值守住了、钳位没守住**——
    // 「用户一动手就赢」这条规矩只贯彻了一半。
    // 现在的语义：数据从视口底下流走就让它流走，显示成空白。诚实，而且视口不会自己漂。
    // 越界的视口由**用户的下一个动作**（滚轮 / 拖动 / 双击复位）收拾。
    void setExtent(const double newLo, const double newHi, const bool follow)
    {
        loLimit = newLo;
        hiLimit = newHi;
        if (follow || !(span() > 0.0) || !(limitSpan() > 0.0))
        {
            lo = newLo;
            hi = newHi;
        }
    }

    // 值 → 像素。pxLo/pxHi 是该轴在控件里的像素两端；纵轴由调用方传反（上小下大）。
    [[nodiscard]] double toPixel(const double v, const double pxLo, const double pxHi) const
    {
        const double s = span();
        return s == 0.0 ? pxLo : pxLo + (v - lo) / s * (pxHi - pxLo);
    }

    [[nodiscard]] double fromPixel(const double px, const double pxLo, const double pxHi) const
    {
        return pxHi == pxLo ? lo : lo + (px - pxLo) / (pxHi - pxLo) * span();
    }

    // 取刻度：线性轴按 1/2/5×10^k，时间轴按秒 / 分 / 时的常用阶梯（免得出现"每 37 秒"这种刻度）。
    [[nodiscard]] QList<double> ticks(const int maxCount) const
    {
        QList<double> out;
        if (!(span() > 0.0) || maxCount < 2)
            return out;
        const double rough = span() / maxCount;
        double step;
        if (timeAxis)
        {
            static constexpr double kLadder[] = {1,   2,   5,    10,   15,   30,    60,    120,   300,
                                                 600, 900, 1800, 3600, 7200, 10800, 21600, 43200, 86400};
            step = kLadder[std::size(kLadder) - 1];
            for (const double s : kLadder)
                if (s >= rough)
                {
                    step = s;
                    break;
                }
        }
        else
        {
            const double mag = std::pow(10.0, std::floor(std::log10(rough)));
            const double norm = rough / mag;
            step = (norm <= 1.0 ? 1.0 : norm <= 2.0 ? 2.0 : norm <= 5.0 ? 5.0 : 10.0) * mag;
        }
        for (double t = std::ceil(lo / step) * step; t <= hi + step * 1e-6; t += step)
            out.append(t);
        return out;
    }

    [[nodiscard]] QString label(const double v) const
    {
        if (timeAxis)
            return QDateTime::fromMSecsSinceEpoch(qRound64(v * 1000.0)).toString(QStringLiteral("HH:mm:ss"));
        const double s = span();
        return QString::number(v, 'f', s >= 100.0 ? 0 : s >= 10.0 ? 1 : 2);
    }
};

class QuickChartItem;

// ------------------------------------------------------------
// ChartLabelLayer —— 文字层：铺在几何层之上，只画字
// ------------------------------------------------------------
class ChartLabelLayer final : public QQuickPaintedItem
{
    Q_OBJECT
public:
    explicit ChartLabelLayer(QuickChartItem *owner);

    void paint(QPainter *painter) override;

private:
    QuickChartItem *owner_; // 父图表（本层是它的子 item，寿命短于它）
};

// ------------------------------------------------------------
// QuickChartItem —— 几何层 + 数据 + 悬停；具体图表继承它
// ------------------------------------------------------------
class QuickChartItem : public QQuickItem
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

    // 悬停读数：吸附到的数据坐标（落在哪根轴上由 hoverOnY_ 定）+ 要显示的多行文字
    struct HoverInfo
    {
        double at = 0.0;
        QString text;
    };

    static constexpr int kXTickTarget = 6; // 目标刻度条数（按 nice step 取整后略有出入）
    static constexpr int kYTickTarget = 8;

    explicit QuickChartItem(QQuickItem *parent = nullptr) : QQuickItem(parent)
    {
        setFlag(ItemHasContents, true);
        setAcceptHoverEvents(true);
        setAcceptedMouseButtons(Qt::LeftButton); // 双击复位要它；滚轮的投递也走这道闸
        labels_ = new ChartLabelLayer(this);
    }

    // [主] 主题由宿主推进来（QQuickItem 没有 QPalette）
    void setColors(const QColor &background, const QColor &foreground, const QColor &grid)
    {
        bg_ = background;
        fg_ = foreground;
        grid_ = grid;
        refresh();
    }

    // ── 悬停联动（并排两块图共用一根轴时用；PMF 直连，receiver = 对方 → 析构自动断连）──
    // 外部推来的坐标只显示、不回发，免得两边互推成环。
    void applyHover(const double coord)
    {
        hover_ = hoverProbe(coord);
        refresh();
    }
    void clearHover()
    {
        if (!hover_)
            return;
        hover_.reset();
        refresh();
    }

    // ── 纵轴联动（并排两块图共用高度轴时用）──────────────────────────────────
    // 形制同 applyHover：**外部推来的只吃不回发**，免得两边互推成环。follow 一起带过来，
    // 所以复位（follow=true）与缩放（follow=false）走同一条线，不必另加信号、不必加防环旗。
    void applyYView(const double lo, const double hi, const bool follow)
    {
        followY_ = follow;
        yAxis_.lo = lo;
        yAxis_.hi = hi;
        refresh();
    }

    // [主] 视图复位：两轴交还给数据，重新跟随。双击触发。
    Q_INVOKABLE void resetView()
    {
        followX_ = followY_ = true;
        xAxis_.lo = xAxis_.loLimit;
        xAxis_.hi = xAxis_.hiLimit;
        yAxis_.lo = yAxis_.loLimit;
        yAxis_.hi = yAxis_.hiLimit;
        emit yViewChanged(yAxis_.lo, yAxis_.hi, true);
        refresh();
    }

    // ── 文字层要读的只读口（不开 friend——本仓库 friend 已全栈归零）──
    [[nodiscard]] const ChartAxis &xAxis() const { return xAxis_; }
    [[nodiscard]] const ChartAxis &yAxis() const { return yAxis_; }
    [[nodiscard]] const QList<Series> &series() const { return series_; }
    [[nodiscard]] const std::optional<HoverInfo> &hover() const { return hover_; }
    [[nodiscard]] QColor foreground() const { return fg_; }
    [[nodiscard]] QColor background() const { return bg_; }
    [[nodiscard]] bool yOnRight() const { return yOnRight_; }

    // 绘图区（去掉给刻度文字与标题留的边距）。纵轴文字靠右时两侧边距对调。
    [[nodiscard]] QRectF plotRect() const
    {
        const double left = yOnRight_ ? kMarginNarrow : kMarginWide;
        const double right = yOnRight_ ? kMarginWide : kMarginNarrow;
        const QRectF r(left, kMarginTop, width() - left - right, height() - kMarginTop - kMarginBottom);
        return r.isValid() ? r : QRectF();
    }

signals:
    // 鼠标在本图上移动 / 离开（坐标在吸附轴上）。并排联动时接到对方的 applyHover / clearHover。
    void hoverMoved(double coord);
    void hoverEnded();
    // 本图的纵轴视口变了（缩放或复位）。并排共用高度轴时接到对方的 applyYView。
    void yViewChanged(double lo, double hi, bool follow);

protected:
    static constexpr double kMarginWide = 64.0;   // 有刻度文字与轴标题的那一侧
    static constexpr double kMarginNarrow = 12.0; // 另一侧
    static constexpr double kMarginTop = 12.0;
    static constexpr double kMarginBottom = 46.0;

    ChartAxis xAxis_;
    ChartAxis yAxis_;
    QList<Series> series_;
    double lineWidth_ = 1.5;
    bool hoverOnY_ = false;  // true: 悬停吸附在纵轴上、画横线（高度剖面图这么用）
    bool yOnRight_ = false;  // true: 纵轴刻度文字与标题画在右侧（并排两块图镜像摆放）

    bool followX_ = true; // 横轴还在跟随数据全幅吗（用户一缩放即假，双击复位转回真）
    bool followY_ = true;

    // 数据 / 范围变了：几何与文字都要重来。
    void refresh()
    {
        update();
        if (labels_)
            labels_->update();
    }

    // ── 子类报「数据全幅变了」——**取代直写 xAxis_.lo/hi**（2026-09-23）─────────────────
    // 缩放上了之后，范围这个量有了**两个写者**：数据（窗口跟着最新一点滑）与用户（滚轮）。
    // 两个写者一个量，就必须定谁赢，否则新数据一到就把用户缩放的结果冲掉。
    // 这里定的是：**用户一动手就赢，直到他双击交还**（followX_/followY_ 就是那面旗）。
    // 本仓库已经第五次栽在「一个量两个写者」上（滑块 value / ComboBox currentIndex /
    // 窗口 x·y / ToolTip.visible），所以这回把旗子摆在明面上，而不是靠调用次序碰运气。
    void setExtentX(const double lo, const double hi) { xAxis_.setExtent(lo, hi, followX_); }
    void setExtentY(const double lo, const double hi) { yAxis_.setExtent(lo, hi, followY_); }

    // 子类给悬停读数：把鼠标处的数据坐标吸附到一个采样点并给出文字；空 = 不显示
    [[nodiscard]] virtual std::optional<HoverInfo> hoverProbe(double) const { return std::nullopt; }

    // 子类在裁剪区内追加自己的图元（网格 / 边框 / 曲线 / 悬停线之外的东西，如风羽）。
    // firstIndex = 头一个可用的子节点下标；**返回追加了几个节点**，基类据此知道从哪儿开始清理多余的。
    // 曲线走 series_ 就够的图表不必理它。
    virtual int drawExtra(QSGNode *, int, const QRectF &) { return 0; }

    // ── 滚轮缩放（2026-09-23）────────────────────────────────────────────────
    // 裸滚轮 = 两轴同缩；**Ctrl = 只横向、Shift = 只纵向**。
    // 按**屏幕方向**绑而不是按语义绑：剖面图的横轴是风速、风羽图的横轴是时间，
    // 让用户记每张图的轴语义是不讲理的，"Ctrl 管左右"到哪张图都成立。
    // 锚点是鼠标位置（见 ChartAxis::zoomAt），不是绘图区中心。
    void wheelEvent(QWheelEvent *event) override
    {
        const double steps = event->angleDelta().y() / 120.0;
        const QRectF r = plotRect();
        if (steps == 0.0 || r.isEmpty())
        {
            event->ignore();
            return;
        }
        const double factor = std::pow(0.8, steps); // 上滚 = 放大 = 跨度变小
        const Qt::KeyboardModifiers mods = event->modifiers();
        const QPointF p = event->position();

        if (!(mods & Qt::ShiftModifier))
        {
            xAxis_.zoomAt(xAxis_.fromPixel(p.x(), r.left(), r.right()), factor);
            followX_ = false;
        }
        if (!(mods & Qt::ControlModifier))
        {
            // 纵轴的像素两端是反的（上小下大），与本文件里 toPixel(v, bottom, top) 的口径一致。
            yAxis_.zoomAt(yAxis_.fromPixel(p.y(), r.bottom(), r.top()), factor);
            followY_ = false;
            emit yViewChanged(yAxis_.lo, yAxis_.hi, false);
        }
        refresh();
        event->accept();
    }

    // ── 拖动平移（2026-09-24 用户定）────────────────────────────────────────
    // **不做框选,改拖动**：与 3D 那张图的「按住拖 = 转」手势一致，一套肌肉记忆走遍全窗。
    // 抓住图往哪儿拖，数据就往哪儿走 ⇒ 视口朝反方向移。两轴同时跟手，不挂修饰键——
    // 修饰键在滚轮那儿已经是"限制到一轴"的意思，拖动再借一次会打架。
    //
    // 桶心锚在绝对零点，拖动时跨度不变 ⇒ 桶长与桶边界都不动，是视口在它们上面滑，
    // 所以风羽平滑跟手、只在桶心越过视口边缘时进出。
    void mousePressEvent(QMouseEvent *event) override
    {
        dragFrom_ = event->position();
        dragging_ = true;
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const QRectF r = plotRect();
        if (!dragging_ || r.isEmpty())
        {
            event->ignore();
            return;
        }
        const QPointF now = event->position();
        const QPointF d = now - dragFrom_;
        dragFrom_ = now;

        if (d.x() != 0.0)
        {
            xAxis_.panBy(-d.x() * xAxis_.span() / r.width());
            followX_ = false;
        }
        if (d.y() != 0.0)
        {
            // 纵轴像素上小下大（toPixel(v, bottom, top)），所以这一项**不**取反。
            yAxis_.panBy(d.y() * yAxis_.span() / r.height());
            followY_ = false;
            emit yViewChanged(yAxis_.lo, yAxis_.hi, false);
        }
        refresh();
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        dragging_ = false;
        event->accept();
    }

    // 双击 = 复位（两轴交还给数据）。没做成按钮：图上本来就没地方摆，双击是图表的通用手势。
    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        dragging_ = false; // 双击前那一下 press 已经把 dragging_ 打开了，别让它留着
        resetView();
        event->accept();
    }

    void hoverMoveEvent(QHoverEvent *event) override
    {
        const QRectF r = plotRect();
        if (r.isEmpty() || !r.contains(event->position()))
        {
            clearHover();
            emit hoverEnded();
            return;
        }
        const double coord = hoverOnY_ ? yAxis_.fromPixel(event->position().y(), r.bottom(), r.top())
                                       : xAxis_.fromPixel(event->position().x(), r.left(), r.right());
        applyHover(coord);
        emit hoverMoved(coord);
    }

    void hoverLeaveEvent(QHoverEvent *) override
    {
        clearHover();
        emit hoverEnded();
    }

    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override
    {
        QQuickItem::geometryChange(newGeometry, oldGeometry);
        if (labels_)
            labels_->setSize(newGeometry.size());
        refresh();
    }

    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;

private:
    // 取（必要时新建）parent 下第 index 个几何节点，并设好颜色与顶点数。
    // **按下标取而不是记成员指针**：场景图随时可能销毁整棵节点树，记指针就要处理悬空。
    static QSGGeometryNode *lineNode(QSGNode *parent, int index, const QColor &color, int vertexCount,
                                     QSGGeometry::DrawingMode mode);

    // 一段粗线摊成两个三角形（6 顶点）。返回写入的顶点数（退化段返 0）。
    static int writeSegment(QSGGeometry::Point2D *v, const QPointF &a, const QPointF &b, float half);

    QColor bg_{20, 22, 26};
    QColor fg_{200, 205, 210};
    QColor grid_{60, 66, 74};
    std::optional<HoverInfo> hover_;
    QPointF dragFrom_;      // 上一次鼠标位置（拖动平移用逐帧增量，不用按下点，免得累积误差）
    bool dragging_ = false;
    ChartLabelLayer *labels_ = nullptr; // 子 item，Qt 对象树接管
};

// ============================================================
// inline 实现
// ============================================================

inline QSGGeometryNode *QuickChartItem::lineNode(QSGNode *parent, const int index, const QColor &color,
                                                 const int vertexCount, const QSGGeometry::DrawingMode mode)
{
    while (parent->childCount() <= index)
    {
        auto *fresh = new QSGGeometryNode;
        auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 0);
        fresh->setGeometry(geometry);
        fresh->setFlag(QSGNode::OwnsGeometry);
        fresh->setMaterial(new QSGFlatColorMaterial);
        fresh->setFlag(QSGNode::OwnsMaterial);
        parent->appendChildNode(fresh);
    }
    auto *node = static_cast<QSGGeometryNode *>(parent->childAtIndex(index));
    auto *material = static_cast<QSGFlatColorMaterial *>(node->material());
    if (material->color() != color)
    {
        material->setColor(color);
        node->markDirty(QSGNode::DirtyMaterial);
    }
    // **绝不让一个节点的顶点数为 0**（2026-09-20 实测，整条路上最坑的一步）：
    // 批渲染器把"出生时 0 顶点"的节点当成空的记下了，此后 allocate 再多顶点、再 markDirty 也不画。
    // 现象极具迷惑性——网格与边框（出生就有顶点）一切正常，曲线（头几帧还没数据）永远不出现，
    // 而调试打印里顶点数、坐标、颜色全是对的。
    // 修法只能是"别变空"：要 0 个顶点时摆两个重合顶点到画布外（零长度线，画不出东西）。
    // **不要改成"换一块新几何再 delete 旧的"**——渲染器本帧还引着旧几何，当场堆损坏（也试过了）。
    const bool empty = vertexCount <= 0;
    const int count = empty ? 2 : vertexCount;
    QSGGeometry *geometry = node->geometry();
    if (geometry->vertexCount() != count)
        geometry->allocate(count);
    geometry->setDrawingMode(empty ? QSGGeometry::DrawLines : mode);
    if (empty)
    {
        QSGGeometry::Point2D *v = geometry->vertexDataAsPoint2D();
        v[0].set(-1.0f, -1.0f);
        v[1].set(-1.0f, -1.0f);
    }
    return node;
}

inline int QuickChartItem::writeSegment(QSGGeometry::Point2D *v, const QPointF &a, const QPointF &b, const float half)
{
    const auto ax = static_cast<float>(a.x());
    const auto ay = static_cast<float>(a.y());
    const auto bx = static_cast<float>(b.x());
    const auto by = static_cast<float>(b.y());
    const float dx = bx - ax;
    const float dy = by - ay;
    const float len = std::hypot(dx, dy);
    if (len < 1e-6f)
        return 0;
    const float nx = -dy / len * half;
    const float ny = dx / len * half;
    v[0].set(ax + nx, ay + ny);
    v[1].set(ax - nx, ay - ny);
    v[2].set(bx + nx, by + ny);
    v[3].set(bx + nx, by + ny);
    v[4].set(ax - nx, ay - ny);
    v[5].set(bx - nx, by - ny);
    return 6;
}

// 节点结构（固定顺序，按下标取）：0 = 网格，1 = 边框，2 = 裁剪节点（其下：各条曲线 + 悬停竖线）
inline QSGNode *QuickChartItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    const QRectF r = plotRect();
    QSGNode *root = oldNode;
    if (!root)
        root = new QSGNode;
    if (r.isEmpty())
        return root;

    // ── 网格：刻度位置的细线 ──
    const QList<double> xTicks = xAxis_.ticks(kXTickTarget);
    const QList<double> yTicks = yAxis_.ticks(kYTickTarget);
    {
        auto *node = lineNode(root, 0, grid_, static_cast<int>(xTicks.size() + yTicks.size()) * 2,
                              QSGGeometry::DrawLines);
        QSGGeometry::Point2D *v = node->geometry()->vertexDataAsPoint2D();
        int n = 0;
        for (const double t : xTicks)
        {
            const auto x = static_cast<float>(xAxis_.toPixel(t, r.left(), r.right()));
            v[n++].set(x, static_cast<float>(r.top()));
            v[n++].set(x, static_cast<float>(r.bottom()));
        }
        for (const double t : yTicks)
        {
            const auto y = static_cast<float>(yAxis_.toPixel(t, r.bottom(), r.top()));
            v[n++].set(static_cast<float>(r.left()), y);
            v[n++].set(static_cast<float>(r.right()), y);
        }
        node->markDirty(QSGNode::DirtyGeometry);
    }

    // ── 边框：四边 box（与从前 QCP 的 setupFullAxesBox 一致）──
    {
        auto *node = lineNode(root, 1, fg_, 8, QSGGeometry::DrawLines);
        QSGGeometry::Point2D *v = node->geometry()->vertexDataAsPoint2D();
        const auto l = static_cast<float>(r.left());
        const auto t = static_cast<float>(r.top());
        const auto rr = static_cast<float>(r.right());
        const auto b = static_cast<float>(r.bottom());
        v[0].set(l, t);
        v[1].set(rr, t);
        v[2].set(rr, t);
        v[3].set(rr, b);
        v[4].set(rr, b);
        v[5].set(l, b);
        v[6].set(l, b);
        v[7].set(l, t);
        node->markDirty(QSGNode::DirtyGeometry);
    }

    // ── 裁剪节点：曲线与悬停线都关在绘图区内 ──
    // 裁剪节点自己也要有几何（只设 setClipRect 不给几何是不够的）。
    while (root->childCount() <= 2)
    {
        auto *fresh = new QSGClipNode;
        fresh->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 4));
        fresh->setFlag(QSGNode::OwnsGeometry);
        fresh->setIsRectangular(true);
        root->appendChildNode(fresh);
    }
    auto *clip = static_cast<QSGClipNode *>(root->childAtIndex(2));
    QSGGeometry::updateRectGeometry(clip->geometry(), r);
    clip->setClipRect(r);
    clip->markDirty(QSGNode::DirtyGeometry);

    // ── 各条曲线：每段两个三角形；NaN 或出了纵轴范围的点直接断开 ──
    const auto half = static_cast<float>(lineWidth_ / 2.0);
    const auto usable = [this](const QPointF &p)
    { return !std::isnan(p.x()) && !std::isnan(p.y()) && p.y() >= yAxis_.lo && p.y() <= yAxis_.hi; };
    for (int s = 0; s < series_.size(); ++s)
    {
        const QList<QPointF> &pts = series_[s].points;
        int segments = 0;
        for (int i = 1; i < pts.size(); ++i)
            if (usable(pts[i - 1]) && usable(pts[i]))
                ++segments;
        auto *node = lineNode(clip, s, series_[s].color, segments * 6, QSGGeometry::DrawTriangles);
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

    // ── 悬停竖线 ──
    {
        auto *node = lineNode(clip, static_cast<int>(series_.size()), fg_, hover_ ? 2 : 0, QSGGeometry::DrawLines);
        if (hover_)
        {
            QSGGeometry::Point2D *v = node->geometry()->vertexDataAsPoint2D();
            if (hoverOnY_) // 吸附在纵轴上 → 画一条横线
            {
                const auto y = static_cast<float>(yAxis_.toPixel(hover_->at, r.bottom(), r.top()));
                v[0].set(static_cast<float>(r.left()), y);
                v[1].set(static_cast<float>(r.right()), y);
            }
            else
            {
                const auto x = static_cast<float>(xAxis_.toPixel(hover_->at, r.left(), r.right()));
                v[0].set(x, static_cast<float>(r.top()));
                v[1].set(x, static_cast<float>(r.bottom()));
            }
        }
        node->markDirty(QSGNode::DirtyGeometry);
    }
    // 子类的额外图元接在悬停线之后
    const int firstExtra = static_cast<int>(series_.size()) + 1;
    const int used = firstExtra + drawExtra(clip, firstExtra, r);
    // 上一帧可能留下更多节点（系列数变少、额外图元变少），多余的收成空
    for (int i = used; i < clip->childCount(); ++i)
        lineNode(clip, i, fg_, 0, QSGGeometry::DrawLines);

    return root;
}

// ------------------------------------------------------------
// ChartLabelLayer —— 刻度文字 / 轴标题 / 图例 / 悬停读数
// ------------------------------------------------------------
inline ChartLabelLayer::ChartLabelLayer(QuickChartItem *owner) : QQuickPaintedItem(owner), owner_(owner)
{
    setAcceptedMouseButtons(Qt::NoButton); // 只显示，不吃事件——悬停归几何层
    setAntialiasing(true);
    setZ(1.0);
}

inline void ChartLabelLayer::paint(QPainter *painter)
{
    const QRectF r = owner_->plotRect();
    if (r.isEmpty())
        return;
    painter->setRenderHint(QPainter::TextAntialiasing, true);
    const QColor fg = owner_->foreground();
    painter->setPen(fg);
    QFont font = painter->font();
    font.setPointSizeF(9.0);
    painter->setFont(font);
    const QFontMetricsF metrics(font);

    // 纵轴刻度（默认右对齐贴着绘图区左沿；靠右摆时改成左对齐贴着右沿）
    const bool yRight = owner_->yOnRight();
    for (const double t : owner_->yAxis().ticks(QuickChartItem::kYTickTarget))
    {
        const double y = owner_->yAxis().toPixel(t, r.bottom(), r.top());
        const QRectF box = yRight ? QRectF(r.right() + 6.0, y - 8.0, width() - r.right() - 6.0, 16.0)
                                  : QRectF(0.0, y - 8.0, r.left() - 6.0, 16.0);
        painter->drawText(box, (yRight ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter,
                          owner_->yAxis().label(t));
    }
    // 横轴刻度（居中挂在绘图区下沿）。两端那个往里收，免得被控件边界切半或跟邻座的图挤在一起。
    for (const double t : owner_->xAxis().ticks(QuickChartItem::kXTickTarget))
    {
        const double x = owner_->xAxis().toPixel(t, r.left(), r.right());
        QRectF box(x - 40.0, r.bottom() + 4.0, 80.0, 16.0);
        if (box.left() < 0.0)
            box.moveLeft(0.0);
        if (box.right() > width())
            box.moveRight(width());
        painter->drawText(box, Qt::AlignHCenter | Qt::AlignTop, owner_->xAxis().label(t));
    }
    // 轴标题
    if (!owner_->xAxis().title.isEmpty())
        painter->drawText(QRectF(r.left(), r.bottom() + 22.0, r.width(), 18.0), Qt::AlignHCenter | Qt::AlignTop,
                          owner_->xAxis().title);
    if (!owner_->yAxis().title.isEmpty())
    {
        painter->save();
        painter->translate(yRight ? width() - 14.0 : 14.0, r.center().y());
        painter->rotate(-90.0);
        painter->drawText(QRectF(-r.height() / 2.0, -9.0, r.height(), 18.0), Qt::AlignCenter, owner_->yAxis().title);
        painter->restore();
    }

    // 图例（绘图区右上角）。只有一条曲线时不画——轴标题已经说清是什么了。
    const QList<QuickChartItem::Series> &series = owner_->series();
    if (series.size() > 1)
    {
        double legendWidth = 0.0;
        for (const auto &s : series)
            legendWidth = std::max(legendWidth, metrics.horizontalAdvance(s.name));
        const QColor bg = owner_->background();
        const QRectF box(r.right() - legendWidth - 34.0, r.top() + 6.0, legendWidth + 28.0,
                         series.size() * 16.0 + 8.0);
        painter->fillRect(box, QColor(bg.red(), bg.green(), bg.blue(), 200));
        painter->setPen(QPen(fg, 1));
        painter->drawRect(box);
        for (int i = 0; i < series.size(); ++i)
        {
            const double y = box.top() + 4.0 + i * 16.0;
            painter->fillRect(QRectF(box.left() + 5.0, y + 6.0, 14.0, 3.0), series[i].color);
            painter->setPen(fg);
            painter->drawText(QRectF(box.left() + 23.0, y, legendWidth + 2.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter,
                              series[i].name);
        }
    }

    // 悬停读数（绘图区左上角；位置与配色同从前的 QCP 版）
    if (const auto &hover = owner_->hover())
    {
        const QStringList lines = hover->text.split(QLatin1Char('\n'));
        double textWidth = 0.0;
        for (const QString &line : lines)
            textWidth = std::max(textWidth, metrics.horizontalAdvance(line));
        const QRectF box(r.left() + 6.0, r.top() + 6.0, textWidth + 12.0, lines.size() * 15.0 + 8.0);
        painter->fillRect(box, QColor(30, 30, 30, 200));
        painter->setPen(Qt::white);
        painter->drawText(box.adjusted(6.0, 4.0, -6.0, -4.0), Qt::AlignLeft | Qt::AlignTop, hover->text);
    }
}

// ============================================================
// applyChartTheme —— 按一份调色板给整棵图表子树推主题（2026-09-21 由退场的 QuickChartHost 搬来）
//
// QQuickItem 没有 QPalette，QML 那层也没有 QWidget 的 changeEvent，故开成自由函数：
// 谁摆这棵树谁来推。根底下可能不止一张图（并排的两块），逐个找——不是 QuickChartItem 的节点跳过、
// 继续往下走（比如 VTK 那块画布，它的主题另有一口）。
// ============================================================
inline void applyChartTheme(QQuickItem *node, const QColor &background, const QColor &foreground,
                            const QColor &grid)
{
    if (!node)
        return;
    if (auto *chart = qobject_cast<QuickChartItem *>(node))
        chart->setColors(background, foreground, grid);
    for (auto *child : node->childItems())
        applyChartTheme(child, background, foreground, grid);
}

// 网格色 = 底色与前景色按 0.72 / 0.28 调出来的一档灰（两种主题下都不抢眼）。
inline void applyChartTheme(QQuickItem *node, const QPalette &palette)
{
    const QColor bg = palette.color(QPalette::Base);
    const QColor fg = palette.color(QPalette::WindowText);
    const QColor grid(qRound(bg.red() * 0.72 + fg.red() * 0.28), qRound(bg.green() * 0.72 + fg.green() * 0.28),
                      qRound(bg.blue() * 0.72 + fg.blue() * 0.28));
    applyChartTheme(node, bg, fg, grid);
}
