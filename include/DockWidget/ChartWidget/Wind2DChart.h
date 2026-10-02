#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <QColor>
#include <QList>
#include <QPointF>
#include <QQuickItem>
#include <QObject>
#include <QString>
#include <QVector>
#include <utility>

#include "Algorithm/RangeGate.h" // 门下标 → 斜距（与风廓线共用的唯一一处换算）
#include "ChartTicks.h"
#include "SeriesChart.h"

// ============================================================
// Wind2DChart.h —— 风速 | CNR 双剖面图（2026-09-20 由 QCP2DBase 改写为 Qt Quick 自绘）
//
// **原名 QCP2DBase / QCP2DPanel / QCP2DConfig**：QCustomPlot 退场后那个名字只剩误导，随本次改写更名。
//
// 并排两块剖面面板（风速 | CNR），共用距离轴，悬停十字线联动。
// **2026-09-27 起没有控件条**：三个区间旋钮（距离 / 风速 / CNR）全删——滚轮缩放 + 拖动平移 +
// 双击复位是它们的绝对上位替代，留着反而要维护「旋钮 ↔ 视口」两份账的同步（用户裁定；
// 形制与风羽图 2026-09-23 删三个旋钮、3D 谱图保留控件条一致——后者的旋钮不是视图范围，
// 是**取哪一行哪一列**，鼠标替代不了）。本类遂只剩「两块面板 + 摆位 + 联动」。
//
// **剖面图的轴是横着的**：横轴 = 本帧数据值，纵轴 = 距离门（天然升序）。于是
//   · 悬停吸附在**纵轴**上、画一条**横线**（底座的 hoverOnY_）；
//   · CNR 那块的纵轴刻度画在右侧（底座的 yOnRight_），两块镜像摆放，中间不重复标距离。
//
// **纵轴是沿波束的斜距，不是高度**（2026-10-02 更正）：本图画的是**单束**的逐门量，束是斜的。
// 从前标题写「高度 (m)」，名实不符；高度 = 斜距 × sin(高度角) 要知道束的朝向，而本图不认识
// 朝向——那是风廓线的事（WindProfile）。同日把门 → 斜距统一到 RangeGate::rangeOf：
// 从前本图写的是 k × 门距（0 号门在 0 m），风廓线写的是 (k+1) × 门距，同一个门差一个门距。
//
// **纵轴的视口单位是门格**（同日）：第 k 门占 [k, k+1)，折线过格心 k+½。米只出现在刻度文字
// 与悬停读数里（见 ticksY / hoverProbe）。**这只对斜距成立**：门 → 斜距不随束的朝向变，
// 所以每一帧都落在同一套门格上；风羽图的纵轴是高度，每列的网格随那一轮的高度角变，走不了门格。
//
// **数据递交零搬运**：纵向位置出生即定（ctor 里算一次），每帧**原地只写值那一列**——与从前在 QCP 的
// 数据容器里只写 value 同一口径，只是现在写的是我们自己的点列。
//
// **不可见不重画**：不用自己判——控件隐藏时 Qt 根本不来画（从前 QCP 版要 stale_ + showEvent 补画）。
// ============================================================

// ============================================================
// Wind2DConfig —— 本图的维度（由型号官邸从宪法填来）
// ============================================================
struct Wind2DConfig
{
    int rowCount;       // 距离门数
    double distPerBin;  // 门距（米，沿波束）
};

// ============================================================
// Wind2DPanel —— 单通道剖面面板（一条曲线）
// ============================================================
class Wind2DPanel final : public SeriesChart
{
    Q_OBJECT
public:
    // name = 曲线名（悬停读数里用），valueTitle = 横轴标题，yOnRight = 纵轴文字画在右侧，
    // valLo/valHi = 值轴量程（风速或 CNR，来自型号宪法——不可推导，只能传）。
    // **距离轴的量程不传**：它由门数与门距推得，本类自己就知道；传进来就是给同一个数
    // 开第二本账（原先 HfnlConfig 里那三个 plt2dDistMin / plt2d*DistMax 正是如此，已随本次删除）。
    Wind2DPanel(const QString &name, const QString &valueTitle, const QColor &color, const int rowCount,
                const double distPerBin, const bool yOnRight, const int valLo, const int valHi)
        : rowCount_(rowCount), distPerBin_(distPerBin > 0.0 ? distPerBin : 1.0), valLo_(valLo), valHi_(valHi)
    {
        hoverOnY_ = true; // 吸附在距离轴上、画横线
        yOnRight_ = yOnRight;
        xAxis_.title = valueTitle;
        yAxis_.title = QStringLiteral("距离 (m)");

        // 纵向位置只在此算一次；此后每帧只改 x（见 setData）。视口单位是门格：第 k 门的点在格心 k+½。
        QList<QPointF> points;
        points.reserve(rowCount_);
        for (int k = 0; k < rowCount_; ++k)
            points.append(QPointF(0.0, k + 0.5));
        series_.append(Series{name, color, std::move(points)});

        // 出生即是完整可画的状态（布局之前直写区间，理由同 AngleChartItem 的 ctor）。
        // 这两个量程讲的就是**母矩阵**，而且**恒定**——本图的界既不看视口也不看像素。
        xAxis_.lo = valLo_;
        xAxis_.hi = valHi_;
        yAxis_.lo = 0.0;
        yAxis_.hi = rowCount_; // 门格：rowCount 个格子
    }

    // [主] 一帧数据到达：**原地只写值那一列**。
    // **尺寸不对整帧不收**（与 VTK3DPanel::setData 同规）：从前按短者截断，短帧会拼出一条新旧混杂的曲线。
    void setData(const QVector<double> &data)
    {
        if (data.size() != rowCount_)
            return;
        QList<QPointF> &points = series_[0].points;
        for (int k = 0; k < rowCount_; ++k)
            points[k].setX(data[k]);
        // **无参那口**：两轴全幅在 ctor 里立过，此后只换值不换范围
        //（横轴是量程、纵轴是门格，都不随这一帧数据动）。
        dataChanged();
    }

protected:
    // 界恒定：横轴是型号宪法给的量程、纵轴是全部门格，都不随数据 / 视口 / 像素变。
    [[nodiscard]] std::pair<double, double> boundsX(double, double) const override
    {
        return {static_cast<double>(valLo_), static_cast<double>(valHi_)};
    }
    [[nodiscard]] std::pair<double, double> boundsY(double, double) const override
    {
        return {0.0, static_cast<double>(rowCount_)};
    }
    // 界与视口、像素都无关 ⇒ 「满视口下的界宽」就是界宽本身。
    [[nodiscard]] double fullSpanX() const override { return static_cast<double>(valHi_ - valLo_); }
    [[nodiscard]] double fullSpanY() const override { return rowCount_; }

    // 刻度。横轴的视口单位就是要显示的量（m/s 或 dB），照数写。
    [[nodiscard]] QList<AxisText> ticksX(const double lo, const double hi, const int target) const override
    {
        return ChartTicks::decimal(lo, hi, target);
    }
    // 纵轴视口走门格，字写**斜距（米）**：格心 k+½ ↦ 第 k 门的斜距 rangeOf(k)，而 rangeOf 对 k 线性
    // ⇒ 斜距(v) = rangeOf(0) + (v − ½)·门距。门 → 斜距的口径只认 RangeGate 那一处。
    [[nodiscard]] QList<AxisText> ticksY(const double lo, const double hi, const int target) const override
    {
        return ChartTicks::decimal(lo, hi, target, RangeGate::rangeOf(0, distPerBin_) - 0.5 * distPerBin_,
                                   distPerBin_);
    }

    // 悬停：鼠标落在哪个门格就读哪个门，横线画在格心
    [[nodiscard]] std::optional<AxisText> hoverProbe(const double dataY) const override
    {
        const QList<QPointF> &points = series_[0].points;
        if (points.isEmpty())
            return std::nullopt;
        const int row = std::clamp(static_cast<int>(std::floor(dataY)), 0, rowCount_ - 1);
        const QPointF &p = points[row];
        return AxisText{p.y(), QStringLiteral("距离  %1 m\n%2  %3")
                                    .arg(RangeGate::rangeOf(row, distPerBin_), 0, 'f', 0)
                                    .arg(series_[0].name)
                                    .arg(p.x(), 0, 'f', 3)};
    }

private:
    int rowCount_;
    double distPerBin_;
    int valLo_; // 值轴量程（型号宪法给的），界恒等于它
    int valHi_;
};

// ============================================================
// Wind2DChart —— 双面板（自包含绘图模块，形同 WindBarbChart）
//
// **没有控件条、没有自持参数**（2026-09-27 全删，见文件头注）。上层只 new 出来摆进设备页、
// 拿 updateWS / updateCNR 喂数据。
// ============================================================
class Wind2DChart final : public QObject
{
    Q_OBJECT
    // ── QML 面：只剩绘图区一样东西要交出去（三个范围参数已于 2026-09-27 随控件条一并删除）──
    Q_PROPERTY(QQuickItem *item READ item CONSTANT)
public:
    // 值轴量程由型号宪法填来；距离轴量程不收，两块面板各自由门数与门距推。
    Wind2DChart(const Wind2DConfig &cfg, int wsMin, int wsMax, int cnrMin, int cnrMax, QObject *parent = nullptr);

    ~Wind2DChart() override { delete root_; } // 两块面板是它的子 item，随它一起走

    [[nodiscard]] QQuickItem *item() const { return root_; }

public Q_SLOTS:
    // 同步方法：必须在 GUI 线程调用（worker 的信号经队列连接到这里）。递交形：COW 份额按值。
    void updateWS(const QVector<double> data) { wsPanel_->setData(data); }
    void updateCNR(const QVector<double> data) { cnrPanel_->setData(data); }

private:
    // 宿主把根 item 尺寸设好之后，本槽把它一分为二（PMF 接根的 widthChanged / heightChanged）。
    void relayout()
    {
        constexpr double kGap = 16.0; // 两块之间留条缝：不然左块的最右刻度和右块的最左刻度会贴成一个词
        const double w = root_->width();
        const double h = root_->height();
        const double half = std::max(0.0, (w - kGap) / 2.0);
        wsPanel_->setPosition(QPointF(0.0, 0.0));
        wsPanel_->setSize(QSizeF(half, h));
        cnrPanel_->setPosition(QPointF(half + kGap, 0.0));
        cnrPanel_->setSize(QSizeF(std::max(0.0, w - half - kGap), h));
    }

    QQuickItem *root_;     // 装两块面板的容器，交出即归宿主
    Wind2DPanel *wsPanel_; // 归 root_
    Wind2DPanel *cnrPanel_;
};

// ============================================================
// Wind2DChart —— inline 实现（header-only）
// ============================================================

inline Wind2DChart::Wind2DChart(const Wind2DConfig &cfg, const int wsMin, const int wsMax, const int cnrMin,
                                const int cnrMax, QObject *parent)
    : QObject(parent), root_(new QQuickItem),
      wsPanel_(new Wind2DPanel(QStringLiteral("风速"), QStringLiteral("风速 (m/s)"), QColor(30, 144, 255),
                               cfg.rowCount, cfg.distPerBin, false, wsMin, wsMax)),
      cnrPanel_(new Wind2DPanel(QStringLiteral("CNR"), QStringLiteral("CNR (dB)"), QColor(255, 100, 50),
                                cfg.rowCount, cfg.distPerBin, true, cnrMin, cnrMax))
{
    wsPanel_->setParentItem(root_);
    cnrPanel_->setParentItem(root_);
    connect(root_, &QQuickItem::widthChanged, this, &Wind2DChart::relayout);
    connect(root_, &QQuickItem::heightChanged, this, &Wind2DChart::relayout);

    // 十字线联动：一块图的悬停坐标推给另一块（距离轴两块共用）。对方只显示、不回发，故不成环。
    connect(wsPanel_, &QuickChartItem::hoverMoved, cnrPanel_, &QuickChartItem::applyHover);
    connect(wsPanel_, &QuickChartItem::hoverEnded, cnrPanel_, &QuickChartItem::clearHover);
    connect(cnrPanel_, &QuickChartItem::hoverMoved, wsPanel_, &QuickChartItem::applyHover);
    connect(cnrPanel_, &QuickChartItem::hoverEnded, wsPanel_, &QuickChartItem::clearHover);
    // **纵向缩放必须联动**：两块面板共用距离轴，各缩各的就对不上行了（横向各管各的——
    // 一边是风速、一边是 CNR，本来就是两个量）。形制同上面的悬停联动：只吃不回发，不成环。
    connect(wsPanel_, &QuickChartItem::yViewChanged, cnrPanel_, &QuickChartItem::applyYView);
    connect(cnrPanel_, &QuickChartItem::yViewChanged, wsPanel_, &QuickChartItem::applyYView);
    // 范围不用在这儿立：两块面板在自己的 ctor 里就把两轴量程定好了（出生即可画）。
}
