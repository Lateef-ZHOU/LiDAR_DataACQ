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
#include <QBasicTimer>
#include <QElapsedTimer>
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
    double lo = 0.0; // 本轴当前**显示的区间**（两根轴的区间合起来才是视口，别在这儿说"视口"）
    double hi = 1.0;

    // ── 缩放的两道界（2026-09-23）──────────────────────────────────────────────
    // loLimit/hiLimit = **数据全幅**，缩不出去（用户说的"每张图都有个最大的矩形窗口"）；
    // minSpan = 放大到此为止（0 = 只受下面那道数值保险约束）。
    // 全幅由子类经 QuickChartItem::setDataExtentX/Y（或 setUserRangeX/Y）报上来，**不要直写 lo/hi**——那会把用户
    // 缩放的结果冲掉（「一个量两个写者」，见 setDataExtentX 处的长注）。
    // **三层，层层派生**（2026-09-25 理清）：
    //   dataLo/dataHi   数据（或用户旋钮）报上来的**原值**，唯一的输入
    //   loLimit/hiLimit 由原值外扩到网格 + 一格得来，是**图元能占到哪儿**
    //   lo/hi           视口；跟随时 = 界，否则归用户
    // 为什么界不能直接等于原值：图元画在**格心**、自己还有宽度，格心可以晚于最后一个
    // 时间戳——界只到最后那个时间戳的话，**拖到最右也露不全最后一根**（2026-09-25 实机撞到）。
    // 把原值单独留一份是为了让外扩**幂等**：每次都从原值重推，而不是在上次结果上再扩一格。
    double dataLo = 0.0;
    double dataHi = 1.0;
    double loLimit = 0.0;
    double hiLimit = 1.0;
    double minSpan = 0.0;

    // 本轴的显示区间现在归谁管：真 = 跟着数据走，假 = 用户自己缩放 / 拖动过，他说了算。
    // **横纵各有一份**——Ctrl / Shift 可以只缩一根轴，所以两轴的归属会不一样。
    // **和上面那两道界是同一个概念的两半**，所以住同一个结构体——2026-09-25 从 QuickChartItem
    // 搬过来的：那时界在这儿、旗在那儿，setExtent 得从外面接一个 follow 形参才能干活，
    // 那个形参就是概念被劈开的证据。
    bool follow = true;

    QString title;
    bool timeAxis = false; // true: lo/hi 是 epoch 秒，刻度按时间阶梯取、文字是 HH:mm:ss

    [[nodiscard]] double span() const { return hi - lo; }
    [[nodiscard]] double limitSpan() const { return hiLimit - loLimit; }

    // 只平移、不改跨度地把本轴区间推回界内。前提：跨度已 ≤ 全幅。
    void slideIntoLimits()
    {
        const double s = span();
        const double full = limitSpan();
        // 跨度已经装不下：直接铺满（这就是缩放那条链的 fallback——"超出界宽就重新缩放到等于
        // 界宽"）。不这么兜的话下面两个 if 会连发——先贴左界、再贴右界，结果反而冲出左界。
        // **界本身是格点，所以铺满仍然落在格线上。**
        //
        // **判据带相对容差**（2026-09-25 用户提的精度顾虑）：跨度与界宽是经由不同的加减法
        // 路径算出来的，浮点上可能差最后一两位。差这么一点点就走"不铺满"的分支，结果是
        // 右端留下 1e-12 米级的缝——看不见，却会让"满幅"这个状态时有时无，调试时极难缠。
        //
        // 顺带记一笔为什么这里本来就相当安全：**格宽取 2 的幂（现为 4 的幂，仍是 2 的幂），
        // 而乘除 2 的幂在二进制浮点里是精确的**（只改阶码），所以量化 `origin + floor((x-origin)/q)*q`
        // 能原样往返、不会一次次漂。这是当初为**嵌套**而选 2 的幂时白送的副作用。
        // 残余只在 ±origin 那两步减加：横轴 origin = 0（连减法都省了，且 epoch 秒在 double 里
        // 是精确整数），纵轴 origin = 30、高度 ≤ 24000，误差约 1e-12 米——对 960 米的格子是噪声。
        if (!(s < full * (1.0 - 1e-12)))
        {
            lo = loLimit;
            hi = hiLimit;
            return;
        }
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

    // 以 anchor（**数据坐标**）为锚缩放**本轴**：factor < 1 放大（跨度变小）。
    // 锚点在区间里的相对位置不变，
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

    // 这一次缩放**本轴实际吃得下多少倍**：跨度受 minSpan 与母矩形夹着，吃不下就返回夹过之后的比例。
    // 裸滚轮两轴同缩时，取两轴中**更受限的那个**一起用，横纵比才不会在触界时走形——
    // 纵轴（高度是固定网格）总比横轴先到顶，往外缩时尤其明显（用户 2026-09-25 实看指出）。
    [[nodiscard]] double achievableFactor(const double factor) const
    {
        const double full = limitSpan();
        const double cur = span();
        if (!(full > 0.0) || !(cur > 0.0) || !std::isfinite(factor))
            return 1.0;
        double s = cur * factor;
        if (minSpan > 0.0)
            s = std::max(s, std::min(minSpan, full));
        s = std::min(s, full);
        s = std::max(s, full * 1e-6);
        return s / cur;
    }

    // 平移**本轴**的显示区间（跨度不变）。**只挪，不做越界检查**（2026-09-25 用户定）。
    //
    // 为什么要拆干净：越界调整本身就是一次平移，而平移若自带越界检查，就成了
    // 「平移 → 检查 → 平移 → 检查」的互调。现状没真递归（slideIntoLimits 只赋值、不回调本函数），
    // 但那是实现细节兜着，不是结构兜着——哪天有人把钳位写成"调用平移"就当场爆。
    // 所以：**这里只管挪，钳位归 slideIntoLimits，两者单向依赖。**
    //
    // **与方向无关**：横轴调它就是左右移、纵轴调它就是上下移，拖动时两根轴各调一次
    //（见 QuickChartItem::mouseMoveEvent；纵轴那一项不取反，因为像素上小下大）。
    void translate(const double delta)
    {
        if (!std::isfinite(delta) || delta == 0.0)
            return;
        lo += delta;
        hi += delta;
    }

    // 本轴的数据全幅变了。跟随中就把显示区间一并拉到全幅；**否则只挪界，一个字都不碰区间**。
    //
    // 这里**不调 slideIntoLimits()**，是 2026-09-24 修掉的一个 bug：原来调了，于是
    // 数据一更新（时间窗往前爬、老数据掉出环形缓冲）就把用户看的那段推着走，用户想盯住
    // 一段过去的数据都盯不住，拖动更是被顶回来。那等于**范围的值守住了、钳位没守住**——
    // 「用户一动手就赢」这条规矩只贯彻了一半。
    // 现在的语义：数据从区间底下流走就让它流走，显示成空白。诚实，而且区间不会自己漂。
    // 越界的区间由**用户的下一个动作**（滚轮 / 拖动 / 双击复位）收拾。
    void setDataExtent(const double newLo, const double newHi)
    {
        dataLo = newLo;
        dataHi = newHi;
        loLimit = newLo; // 无网格时界就等于原值；有网格的由 applyGrid 重推
        hiLimit = newHi;
        if (follow || !(span() > 0.0) || !(limitSpan() > 0.0))
        {
            lo = newLo;
            hi = newHi;
        }
    }

    // 人定的量程（风速 / CNR 图的三个区间旋钮）。**总是跳过去并交回跟随**：
    // 他刚把旋钮拧到这儿，就是要看这段——这跟"数据在背后悄悄长"是两回事，不该被 follow 拦住。
    void setUserRange(const double newLo, const double newHi)
    {
        dataLo = newLo;
        dataHi = newHi;
        loLimit = newLo;
        hiLimit = newHi;
        lo = newLo;
        hi = newHi;
        follow = true;
    }

    // 按网格重推界与视口（见 QuickChartItem::gridX 的长注）。**从 dataLo/dataHi 重推，所以幂等**
    //——反复调不会一格一格越扩越大。
    //
    // 界 = 原值外扩到格点**再各多留一整格**。多那一格的理由（2026-09-25 用户实看后定）：
    // 只对齐到格点的话，两端那根图元的中心恰好距边界半格，而它自己就有将近半格宽——擦着边，
    // 稍有出入就被裁掉一半。多留一格之后两端各有一整格空白当边距，最新 / 最旧那根完整可见。
    //
    // **界要不要跟随都得重推**：用户缩放过之后视口归他，但"能拖到哪儿"仍然由界说了算——
    // 界不外扩的话，他拖到最右也够不着最后那根的格心。视口则只在跟随时才跟着走。
    void applyGrid(const double origin, const double step)
    {
        const double q = std::abs(step);
        if (!(q > 0.0) || !std::isfinite(origin))
            return;
        // **正好取整格的外沿，不再多留一格**（2026-09-25 用户定）：那一格边距原本是在补偿
        // 「视口与格线错位」，而现在缩放本身就落在格线上、错位没了，边距也就没有理由存在——
        // 留着反而是越往细里缩放显得越大的那块空白。
        loLimit = origin + std::floor((dataLo - origin) / q) * q;
        hiLimit = origin + std::ceil((dataHi - origin) / q) * q;
        if (follow)
        {
            lo = loLimit;
            hi = hiLimit;
        }
        // **不跟随时一个字都不碰视口**，连钳位都不做——同 setDataExtent 处那条长注：
        // 数据更新不许推走用户看的那段。越界交给用户的下一个动作收拾。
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
        yAxis_.follow = follow;
        yAxis_.lo = lo;
        yAxis_.hi = hi;
        refresh();
    }

    // [主] 视图复位：两轴交还给数据，重新跟随。双击触发。
    Q_INVOKABLE void resetView()
    {
        xAxis_.follow = yAxis_.follow = true;
        xAxis_.lo = xAxis_.loLimit;
        xAxis_.hi = xAxis_.hiLimit;
        yAxis_.lo = yAxis_.loLimit;
        yAxis_.hi = yAxis_.hiLimit;
        emit yViewChanged(yAxis_.lo, yAxis_.hi, true);
        refresh();
    }

    // 子类往文字层补自己的字（图例之类）。plot = 绘图区。与几何层的 drawMarks 对称：
    // 一个吐顶点、一个吐字。**公开是因为调用者 ChartLabelLayer 是另一个对象**（见 drawMarks 处）。
    virtual void paintMarkLabels(QPainter *, const QRectF &) const {}

    // ── 文字层要读的只读口（不开 friend——本仓库 friend 已全栈归零）──
    [[nodiscard]] const ChartAxis &xAxis() const { return xAxis_; }
    [[nodiscard]] const ChartAxis &yAxis() const { return yAxis_; }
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
    // 本图的**纵轴区间**变了（缩放或复位）。并排共用高度轴时接到对方的 applyYView。
    void yViewChanged(double lo, double hi, bool follow);

protected:
    static constexpr double kMarginWide = 64.0;   // 有刻度文字与轴标题的那一侧
    static constexpr double kMarginNarrow = 12.0; // 另一侧
    static constexpr double kMarginTop = 12.0;
    static constexpr double kMarginBottom = 46.0;

    ChartAxis xAxis_;
    ChartAxis yAxis_;
    // 缩放要不要走过渡动画。**风羽图关掉**：它的桶长是 2 的幂，动画中途跨档时风羽会
    // 成对并起来——那一下是硬切不是渐变，动画反而把这个突变拖长、更显眼。曲线图没有档位，
    // 插值多少都是连续的，所以开着好看。这是个数据成员不是虚函数：子类 ctor 里设一次就完了。
    bool animateZoom_ = true;

    bool hoverOnY_ = false; // true: 悬停吸附在纵轴上、画横线（高度剖面图这么用）
    bool yOnRight_ = false; // true: 纵轴刻度文字与标题画在右侧（并排两块图镜像摆放）

    // 数据 / 范围变了：几何与文字都要重来。
    void refresh()
    {
        update();
        if (labels_)
            labels_->update();
    }

    // ── 子类报范围：**两道门、两个意思**（2026-09-25 拆开）────────────────────────────
    // 从前只有一个 setExtent，三张图喂进去的却是两种东西：风羽图 / 角度图喂的是
    // 「数据长到哪儿了」，风速 / CNR 图喂的是「人把旋钮拧到哪儿了」。一个口两个意思，
    // 读代码的人分不出是谁在说话，follow 在第三张上的行为也只是**碰巧**对。现在分开：
    //
    //   setDataExtentX/Y —— 数据报全幅。跟随中才拉那根轴的区间；用户缩放过就只挪界、不碰区间。
    //   setUserRangeX/Y  —— 人定量程。**总是**跳过去并交回跟随：他刚拧了旋钮，就是要看这段。
    //
    // 这两个不是纯转发皮（仓库规矩「纯转发皮不留」）——它们还要按子类声明的网格对齐视口，
    // 那是 snapToGrid 的活，皮下有肉。
    void setDataExtentX(const double lo, const double hi)
    {
        xAxis_.setDataExtent(lo, hi);
        reconcile();
    }
    void setDataExtentY(const double lo, const double hi)
    {
        yAxis_.setDataExtent(lo, hi);
        reconcile();
    }
    void setUserRangeX(const double lo, const double hi)
    {
        xAxis_.setUserRange(lo, hi);
        reconcile();
    }
    void setUserRangeY(const double lo, const double hi)
    {
        yAxis_.setUserRange(lo, hi);
        reconcile();
    }

    // 子类给悬停读数：把鼠标处的数据坐标吸附到一个采样点并给出文字；空 = 不显示
    [[nodiscard]] virtual std::optional<HoverInfo> hoverProbe(double) const { return std::nullopt; }

    // ── 子类的图元：两个对称的口，一个吐顶点、一个吐字 ──────────────────────────────
    // **基类不知道自己画的是折线还是风羽**，它只管画布（轴 / 网格 / 边框 / 悬停线）与导航。
    // 折线不是基类的内置图元——它住 SeriesChart（见 SeriesChart.h），与风羽图平级。
    //
    // 一根轴的网格：图元落在 origin + k·step 的格子上。**要在 drawMarks 之前声明**——
    // 嵌套类型得先于用到它的成员函数出现。
    struct AxisGrid
    {
        double origin = 0.0;
        double step = 0.0;

        // **视口允许的格子数区间**。这是打破反馈环的关键，别删。
        //
        // 格宽 q 是由跨度算出来的（q = f(跨度)，阶跃函数），而量化又要改跨度——
        // 量化一旦把跨度推过一条档位线，下一次算 q 就换档，于是「算 q → 量化 → 算 q」来回弹。
        // 2026-09-25 纵向缩放完全失效就是这么来的：迭代在 960 与 3840 两档之间弹，
        // 第二轮把跨度撑回满幅，看着就是纹丝不动。
        // **这个环与 1:2 还是 1:4 无关**——1:2 只是档位线密、每次扰动占比小，踩中的概率低，
        // 一直躲着而已（用户 2026-09-25 指出，我先前误判成"1:4 的锅"）。
        //
        // 断环的办法：q 的选法本来就等价于「格子数落在某个固定区间内」，而**那个区间只跟
        // 绘图区尺寸有关、跟跨度无关**。量化时把格子数钳进去，n·q 必然仍在带内 ⇒ f(n·q) == q
        // ⇒ **q 一步到位就是不动点**，迭代和振荡都不可能存在。
        int minCells = 1;
        int maxCells = 1 << 20;
    };

    // drawMarks（**β**）：在裁剪区内追加几何节点。firstIndex = 头一个可用的子节点下标；
    //   **返回追加了几个**，基类据此摆悬停线并清理上一帧留下的多余节点。
    //   **只收原始量**（裁剪节点、起始下标、绘图区）：格子要用就自己调 gridX/gridY 算
    //   （2026-09-25 用户定，函数参数坚持收原始参数，派生量各自算，免得传进来的是陈的）。
    //   重算安全的前提是 **格子数被钳在带内、q 因此是不动点**（见 AxisGrid::minCells）——静止时 α(跨度) 必然等于视口
    //   对齐的那个格宽。但**务必调 α 而不是另写一遍公式**，否则两处会飘。
    // （另一半 paintMarkLabels 在 public 区——它的调用者是 ChartLabelLayer，**另一个对象**，
    //  protected 够不着，而本仓库 friend 已全栈归零。照「虚函数直接公开」那条修正案办。）
    virtual int drawMarks(QSGNode *, int, const QRectF &) { return 0; }

    // ── 子类声明自己的网格（2026-09-25）────────────────────────────────────────────
    // 交空 = 这条轴是连续的，基类什么都不做。交了就是说「我的图元落在 origin + k·step 的格子上」，
    // 基类**跟随时**把视口两端外扩到整格——不扩的话两端那半格的格心落在视口外、整格不画，
    // 最新一列会长时间不显示（风羽图上最坏要等一小时，见 gridX 的实现）。
    //
    // **这个口存在的理由是边界，不是复用**：在此之前风羽图伸手去读 followX_/followY_ 自己对齐，
    // 那是子类拿交互状态做布局决策。现在反过来问它「你的格子在哪」，交互状态留在基类。
    //
    // step 可以是**当前帧算出来的**（风羽图的桶长随跨度变），不必是常量。
    // **残余**：外扩会让跨度变大，偶尔把 step 顶到下一档，那一帧会再扩一次；
    // 因为风羽图的档是 2 的幂、边界嵌套，**最多再长一次就稳**，不发散。
    // 形参是**假设的跨度**，不是当前跨度：缩放要先问"落到目标跨度之后格子有多大"，才能把
    // 目标量化到那个格子上。传当前跨度就得到当前的格子——snapToGrid 就是这么用的。
    [[nodiscard]] virtual std::optional<AxisGrid> gridX(double) const { return std::nullopt; }
    [[nodiscard]] virtual std::optional<AxisGrid> gridY(double) const { return std::nullopt; }

    // 把区间量化成**整数个格子，且两端正好落在格子的外沿**。
    //
    // 这是 2026-09-25 用户定的口径：**边界由抽稀结果决定，不是先定边界再去对齐它**——
    // 左边界 = 最左那个格子的起点，右边界 = 最右那个格子的终点。于是每个画出来的图元
    // 天然整个在内（图元宽 = 格距 × kBarbFill < 格距，居中放，两侧各余一点），
    // **原先那「界再多留一格」的边距因此不需要存在**：它本来就只是在补偿错位。
    //
    // 用 floor/ceil（取外沿）而不是 round：round 会把边上那半个格子切掉。
    // 这不会造成「二次缩放」——那个毛病的来因是**缩放动画结束之后又起一段动画**，
    // 现在量化发生在动画开始**之前**，全程只有一次运动。
    // ── 一次缩放：**锚点严格不动** ──────────────────────────────────────────────
    //   量化目标跨度 → 折成实际倍率 → zoomAt（它本来就保锚点）→ 母矩形 → 钳回界内
    //
    // 关键是**量化发生在 zoomAt 之前**。先前是反过来的：先 zoomAt、再把 lo 对齐到格线，
    // 于是位置被事后挪动最多半格——纵向满幅时 q = 3840 m，半格就是视野的 7%，
    // 每滚一格画面就从鼠标底下溜走一截（用户 2026-09-25 实看指出）。
    // 两张曲线图没有网格、这条路直接返回，所以只有风羽图现形。
    //
    // **代价是有意付的**：视口两端不再落在格线上，缩放过之后两端那格会被裁掉一部分。
    // 跟随态不受影响（那时视口 = 界，而界本来就是格点）。选它的理由：鼠标定心是强预期，
    // 破坏它比边缘裁切显眼得多；而且**平移本来就不对齐位置**，缩放若对齐，两者自相矛盾。
    //
    // 格子数仍然钳在带内（见 AxisGrid::minCells），所以 q 依旧是不动点，反馈环依旧是断的。
    template <typename GridFn>
    static void zoomAxis(ChartAxis &a, GridFn grid, const double anchor, const double factor)
    {
        double f = factor;
        const double cur = a.span();
        if (const auto g = grid(cur * factor); g && std::abs(g->step) > 0.0 && cur > 0.0)
        {
            const double q = std::abs(g->step);
            const double nMax = std::max(1, g->maxCells);
            const double nMin = std::clamp(static_cast<double>(std::max(1, g->minCells)), 1.0, nMax);
            const double n = std::clamp(std::round(cur * factor / q), nMin, nMax);
            f = n * q / cur; // 折成实际倍率：跨度落在整数个格上，锚点交给 zoomAt 去守
        }
        a.zoomAt(anchor, f);
        a.follow = false;
        if (const auto g = grid(a.span())) // 母矩形跟着**缩放后**的格宽走
            a.applyGrid(g->origin, g->step);
        a.slideIntoLimits();
    }

    // ── **操作核心**（2026-09-25 用户定的形制）────────────────────────────────────
    // 缩放 / 平移 / 数据更新三条链，各自只管改"声明"——改视口，或改数据——改完**一律落到
    // 这里**：按当前跨度取格宽（α）→ 界跟着格宽与数据重推 → 越界检查并调整 → 重绘。
    //
    // 于是"越界调整"只有这一个出口，平移那头就不必自带检查（见 ChartAxis::translate 的长注），
    // 互调的隐患结构性消失。
    //
    // **一律重绘，不做 IfNeed 判断**：三条链走到这儿时都已经有实质变化了——缩放平移改了视口，
    // 数据更新多了一列（跟随时还会连带改视口）。省这一次 update() 换不回什么（Qt 本来就合并
    // 重绘请求），却要冒"某种情形下漏画"的险。
    void reconcile()
    {
        if (!plotRect().isEmpty())
        {
            // 界跟着当前格宽走。**跟不跟随都要重推**：界是「图元能占到哪儿」，是拖动的边界，
            // 与视口归谁管无关；视口它自己只在跟随时才被 applyGrid 带着动。
            if (const auto g = gridX(xAxis_.span()))
                xAxis_.applyGrid(g->origin, g->step);
            if (const auto g = gridY(yAxis_.span()))
                yAxis_.applyGrid(g->origin, g->step);
            xAxis_.slideIntoLimits(); // 越界检查 + 调整（纯平移，不会回头再触发检查）
            yAxis_.slideIntoLimits();
        }
        refresh();
    }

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

        // 目标区间先算出来（在**当前**区间上作用一次缩放），再交给动画去逼近。
        // 连滚时不是"排队播完一个再播下一个"：每一次滚轮都从**当前动画所在的位置**重新算目标，
        // 所以快速连滚是一路顺下去的，不会攒出一串要补播的动画。
        ChartAxis tx = xAxis_;
        ChartAxis ty = yAxis_;
        const bool doX = !(mods & Qt::ShiftModifier);
        const bool doY = !(mods & Qt::ControlModifier);

        // **两轴同缩时锁住横纵比**（2026-09-25 用户实看指出）：给同一个 factor 只是"理论上"
        // 比例不变——zoomAt 里有钳位，某一轴触界（到了 minSpan 或母矩形）就吃不下这个 factor，
        // 另一轴还在照吃，比例当场走形。纵轴的高度是固定网格、总比横轴先到顶，往外缩时尤其明显。
        // 所以先问两轴各自吃得下多少，取**更保守的那个**（离 1 更近的）一起用。
        // Ctrl / Shift 是明确的单轴缩放，不参与联动。
        double f = factor;
        if (doX && doY)
        {
            const double fx = tx.achievableFactor(factor);
            const double fy = ty.achievableFactor(factor);
            // **饱和的轴不许否决另一轴**（2026-09-25 实测回归，当场改）。
            // achievableFactor 对**已经满幅**的轴交回 1.0（一动不能动）；拿它去做 min/max，
            // 就把整个缩放钉死——纵轴的高度是固定网格、几乎总是先到满幅，于是"放粗"常驻失灵。
            // 联动本是为了防比例走形，结果成了否决权。**死掉的控件比比例漂移糟得多**，
            // 所以只有两轴都还动得了时才对齐比例；有一轴动不了，另一轴照常走。
            constexpr double kStuck = 1e-9;
            if (std::abs(fx - 1.0) > kStuck && std::abs(fy - 1.0) > kStuck)
                f = (factor < 1.0) ? std::max(fx, fy) : std::min(fx, fy);
        }
        if (doX)
            zoomAxis(tx, [this](const double sp) { return gridX(sp); },
                     tx.fromPixel(p.x(), r.left(), r.right()), f);
        if (doY)
            // 纵轴的像素两端是反的（上小下大），与本文件里 toPixel(v, bottom, top) 的口径一致。
            zoomAxis(ty, [this](const double sp) { return gridY(sp); },
                     ty.fromPixel(p.y(), r.bottom(), r.top()), f);
        applyView(tx.lo, tx.hi, ty.lo, ty.hi, tx.follow, ty.follow);
        event->accept();
    }

    // ── 把两根轴挪到目标区间：要么直接到位，要么补一段过渡动画 ──────────────────────
    // **动画只是观感，不是状态**：目标值一次算定，动画只负责把显示值推过去。中途再来一次
    // 缩放就从当前位置重新算目标（见 wheelEvent 的注释），所以不会积压。
    void applyView(const double xLo, const double xHi, const double yLo, const double yHi, const bool xFollow,
                   const bool yFollow)
    {
        xAxis_.follow = xFollow;
        yAxis_.follow = yFollow;
        if (!animateZoom_)
        {
            xAxis_.lo = xLo;
            xAxis_.hi = xHi;
            yAxis_.lo = yLo;
            yAxis_.hi = yHi;
            emit yViewChanged(yAxis_.lo, yAxis_.hi, yFollow);
            refresh();
            return;
        }
        fromX_ = xAxis_;
        fromY_ = yAxis_;
        toXLo_ = xLo;
        toXHi_ = xHi;
        toYLo_ = yLo;
        toYHi_ = yHi;
        anim_.start(); // 重新计时：连滚时每一下都重新起一段，不排队
        if (!ticker_.isActive())
            ticker_.start(kAnimTickMs, this);
    }

    void timerEvent(QTimerEvent *event) override
    {
        if (event->timerId() != ticker_.timerId())
        {
            QQuickItem::timerEvent(event);
            return;
        }
        const double t = std::clamp(anim_.elapsed() / static_cast<double>(kAnimMs), 0.0, 1.0);
        // ease-out（1-(1-t)³）：起手快、收尾慢。缩放看的是"落到哪儿"，收尾慢才看得清落点。
        const double k = 1.0 - std::pow(1.0 - t, 3.0);
        const auto lerp = [k](const double a, const double b) { return a + (b - a) * k; };
        xAxis_.lo = lerp(fromX_.lo, toXLo_);
        xAxis_.hi = lerp(fromX_.hi, toXHi_);
        yAxis_.lo = lerp(fromY_.lo, toYLo_);
        yAxis_.hi = lerp(fromY_.hi, toYHi_);
        emit yViewChanged(yAxis_.lo, yAxis_.hi, yAxis_.follow);
        refresh();
        if (t >= 1.0)
        {
            ticker_.stop();
            // 跨度定了，按**新**跨度重推界——边距那一格才会跟着缩放一起变，
            // 不然它会冻在上一次的粗粒度上，越往细里缩显得越大（用户 2026-09-25 指出）。
            // 只动界不动视口（applyGrid 在不跟随时不碰视口），所以不会有二次缩放。
            reconcile();
        }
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

        // **平移链：只改视口 → 落到核心**（越界检查与调整、重绘都归核心）。
        // 平移保持跨度不变 ⇒ 格宽不变 ⇒ 界也不变，所以核心在这条链上实质只做一次钳位。
        if (d.x() != 0.0)
        {
            xAxis_.translate(-d.x() * xAxis_.span() / r.width());
            xAxis_.follow = false;
        }
        if (d.y() != 0.0)
        {
            // 纵轴像素上小下大（toPixel(v, bottom, top)），所以这一项**不**取反。
            yAxis_.translate(d.y() * yAxis_.span() / r.height());
            yAxis_.follow = false;
        }
        reconcile();
        emit yViewChanged(yAxis_.lo, yAxis_.hi, yAxis_.follow); // 钳位之后再发，对面拿到的才是定稿
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        dragging_ = false;
        reconcile(); // 松手再落一次核心（跨度没变 ⇒ 格宽不变，多半只是一次空钳位）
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
        // **尺寸变了也要重新对齐网格**（2026-09-25 修）。两个理由：
        //   · 网格步长依赖绘图区像素（风羽图的桶长按像素预算取 2 的幂），窗口一缩放就该重算；
        //   · 更要紧的是**时序**——数据可能在布局之前就灌进来了（演示数据就是在 Workbench
        //     构造体里填的），那时 plotRect() 还是空的、snapToGrid 直接返回，此后若无新数据
        //     就再也没人对齐过。表现是**两端的风羽被切掉一半**，看着像渲染 bug。
        reconcile();
        refresh();
    }

    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;

    // ── 给子类画图元用的两个原语（protected，非 private）──
    // 仓库规矩是「基类 protected 只放 const 数据、可变点全私有虚」，但同一条的修订案
    // 「protected 另容原语与只读口」正是这两个：它们是无状态的静态工具，不是可变点，
    // 而 drawMarks 的实现者（SeriesChart / WindBarbItem）非用不可。

    // 取（必要时新建）parent 下第 index 个几何节点，并设好颜色与顶点数。
    // **按下标取而不是记成员指针**：场景图随时可能销毁整棵节点树，记指针就要处理悬空。
    static QSGGeometryNode *lineNode(QSGNode *parent, int index, const QColor &color, int vertexCount,
                                     QSGGeometry::DrawingMode mode);

    // 一段粗线摊成两个三角形（6 顶点）。返回写入的顶点数（退化段返 0）。
    static int writeSegment(QSGGeometry::Point2D *v, const QPointF &a, const QPointF &b, float half);

private:
    QColor bg_{20, 22, 26};
    QColor fg_{200, 205, 210};
    QColor grid_{60, 66, 74};
    std::optional<HoverInfo> hover_;
    QPointF dragFrom_;      // 上一次鼠标位置（拖动平移用逐帧增量，不用按下点，免得累积误差）
    bool dragging_ = false;

    // 缩放过渡动画（拖动**不走**动画：拖动本来就跟手，插值只会变成延迟）
    static constexpr int kAnimMs = 160;
    static constexpr int kAnimTickMs = 16;
    QBasicTimer ticker_;
    QElapsedTimer anim_;
    ChartAxis fromX_, fromY_;
    double toXLo_ = 0.0, toXHi_ = 0.0, toYLo_ = 0.0, toYHi_ = 0.0;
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

    // ── 子类的图元：**基类不知道那是折线还是风羽**，只给一块裁剪区和一个起始下标 ──
    // α 在此算一次，往下传给 β。**全帧只算这一处**。
    const int marks = drawMarks(clip, 0, r);

    // ── 悬停线：排在图元**之后** ⇒ 画在图元之上。它是交互反馈，不该被内容盖住 ──
    {
        auto *node = lineNode(clip, marks, fg_, hover_ ? 2 : 0, QSGGeometry::DrawLines);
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
    // 上一帧可能留下更多节点（图元变少），多余的收成空
    for (int i = marks + 1; i < clip->childCount(); ++i)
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

    // 子类的字（图例之类）。**基类不知道有"图例"这回事**——图例是折线族的东西，
    // 住 SeriesChart。这一口与几何层的 drawMarks 对称：一个吐顶点、一个吐字。
    owner_->paintMarkLabels(painter, r);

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
