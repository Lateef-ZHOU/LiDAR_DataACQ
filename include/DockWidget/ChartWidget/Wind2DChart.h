#pragma once
#include <algorithm>
#include <functional>
#include <initializer_list>
#include <utility>
#include <QColor>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QList>
#include <QPointF>
#include <QQuickItem>
#include <QString>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

#include "Params/RangeForSlider.h"
#include "QuickChartHost.h"
#include "QuickChartItem.h"

// ============================================================
// Wind2DChart.h —— 风速 | CNR 双剖面图（2026-09-20 由 QCP2DBase 改写为 Qt Quick 自绘）
//
// **原名 QCP2DBase / QCP2DPanel / QCP2DConfig**：QCustomPlot 退场后那个名字只剩误导，随本次改写更名。
//
// 形制与从前一致：一块 QWidget，上面并排两块剖面面板（风速 | CNR），下面一条控件条（距离 / 风速 / CNR 区间）。
// 两块面板共用高度轴，悬停十字线联动。
//
// **剖面图的轴是横着的**：横轴 = 本帧数据值，纵轴 = 高度（天然升序）。于是
//   · 悬停吸附在**纵轴**上、画一条**横线**（底座的 hoverOnY_）；
//   · CNR 那块的纵轴刻度画在右侧（底座的 yOnRight_），两块镜像摆放，中间不重复标高度。
//
// **数据递交零搬运**：高度出生即定（ctor 里算一次），每帧**原地只写值那一列**——与从前在 QCP 的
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
    double distPerBin;  // 每门对应的高度（米）
};

// ============================================================
// Wind2DPanel —— 单通道剖面面板（一条曲线）
// ============================================================
class Wind2DPanel final : public QuickChartItem
{
    Q_OBJECT
public:
    // name = 曲线名（悬停读数里用），valueTitle = 横轴标题，yOnRight = 纵轴文字画在右侧
    Wind2DPanel(const QString &name, const QString &valueTitle, const QColor &color, const int rowCount,
                const double distPerBin, const bool yOnRight)
        : rowCount_(rowCount), distPerBin_(distPerBin > 0.0 ? distPerBin : 1.0)
    {
        hoverOnY_ = true; // 吸附在高度轴上、画横线
        yOnRight_ = yOnRight;
        xAxis_.title = valueTitle;
        yAxis_.title = QStringLiteral("高度 (m)");

        // 高度只在此算一次；此后每帧只改 x（见 setData）。
        QList<QPointF> points;
        points.reserve(rowCount_);
        for (int k = 0; k < rowCount_; ++k)
            points.append(QPointF(0.0, k * distPerBin_)); // 第 k 门从 0 起，高度 k × distPerBin
        series_.append(Series{name, color, std::move(points)});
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
        refresh();
    }

    // [主] 范围全由上层（Wind2DChart 读参数）传入，本类不缓存、不自适应、不向上回报。
    void setRanges(const int distLo, const int distHi, const int valLo, const int valHi)
    {
        yAxis_.lo = distLo;
        yAxis_.hi = distHi;
        xAxis_.lo = valLo;
        xAxis_.hi = valHi;
        refresh();
    }

protected:
    // 悬停：把高度吸附到最近的一个距离门，读出该门的值
    [[nodiscard]] std::optional<HoverInfo> hoverProbe(const double dataY) const override
    {
        const QList<QPointF> &points = series_[0].points;
        if (points.isEmpty())
            return std::nullopt;
        const int row = std::clamp(qRound(dataY / distPerBin_), 0, rowCount_ - 1);
        const QPointF &p = points[row];
        return HoverInfo{p.y(), QStringLiteral("高度  %1 m\n%2  %3")
                                    .arg(p.y(), 0, 'f', 0)
                                    .arg(series_[0].name)
                                    .arg(p.x(), 0, 'f', 3)};
    }

private:
    int rowCount_;
    double distPerBin_;
};

// ============================================================
// Wind2DChart —— 双面板 + 底部控件条（自包含绘图模块，形同 VTK3DBase / WindBarbChart）
//
// **自持区间参数**（距离 / 风速 / CNR），ctor 内自连到两块面板。上层只 new 出来摆进设备页、
// 拿 updateWS / updateCNR 喂数据。
// ============================================================
class Wind2DChart final : public QWidget
{
    Q_OBJECT
public:
    Wind2DChart(const Wind2DConfig &cfg, int distMin, int distMax, int wsMin, int wsMax, int cnrMin, int cnrMax,
                const std::function<void(const QString &)> &m, QWidget *parent = nullptr);

public slots:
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

    // 读当前参数 → 下发面板。范围真源只此一份（参数对象），面板不留副本、不回报 →
    // 结构上无 panel→控制 的反向边，杜绝「数据改范围→范围触发重绘→再改范围」的环。
    // rangeEdited(int,int) → 无参槽（Qt 允许信号实参多于槽）；receiver=this → 析构自动断连。
    void applyWSRange() { wsPanel_->setRanges(dist_.lower(), dist_.upper(), ws_.lower(), ws_.upper()); }
    void applyCNRRange() { cnrPanel_->setRanges(dist_.lower(), dist_.upper(), cnr_.lower(), cnr_.upper()); }
    void applyDistRange() { applyWSRange(); applyCNRRange(); } // 距离范围两图共用，改动同刷

    IntRangeForSlider dist_, ws_, cnr_; // 自持区间参数（声明在指针之前，ctor 体内先用）
    QQuickItem *root_;                  // 装两块面板的容器，交出即归宿主
    Wind2DPanel *wsPanel_;              // 归 root_
    Wind2DPanel *cnrPanel_;
};

// ============================================================
// Wind2DChart —— inline 实现（header-only）
// ============================================================

inline Wind2DChart::Wind2DChart(const Wind2DConfig &cfg, const int distMin, const int distMax, const int wsMin,
                                const int wsMax, const int cnrMin, const int cnrMax,
                                const std::function<void(const QString &)> &m, QWidget *parent)
    : QWidget(parent),
      dist_("距离范围", distMin, distMax, m),
      ws_("风速范围", wsMin, wsMax, wsMin, wsMax, m),
      cnr_("CNR 范围", cnrMin, cnrMax, cnrMin, cnrMax, m),
      root_(new QQuickItem),
      wsPanel_(new Wind2DPanel(QStringLiteral("风速"), QStringLiteral("风速 (m/s)"), QColor(30, 144, 255),
                               cfg.rowCount, cfg.distPerBin, false)),
      cnrPanel_(new Wind2DPanel(QStringLiteral("CNR"), QStringLiteral("CNR (dB)"), QColor(255, 100, 50),
                                cfg.rowCount, cfg.distPerBin, true))
{
    wsPanel_->setParentItem(root_);
    cnrPanel_->setParentItem(root_);
    connect(root_, &QQuickItem::widthChanged, this, &Wind2DChart::relayout);
    connect(root_, &QQuickItem::heightChanged, this, &Wind2DChart::relayout);

    connect(&dist_, &IntRangeForSlider::rangeEdited, this, &Wind2DChart::applyDistRange);
    connect(&ws_, &IntRangeForSlider::rangeEdited, this, &Wind2DChart::applyWSRange);
    connect(&cnr_, &IntRangeForSlider::rangeEdited, this, &Wind2DChart::applyCNRRange);
    // 十字线联动：一块图的悬停坐标推给另一块（高度轴两块共用）。对方只显示、不回发，故不成环。
    connect(wsPanel_, &QuickChartItem::hoverMoved, cnrPanel_, &QuickChartItem::applyHover);
    connect(wsPanel_, &QuickChartItem::hoverEnded, cnrPanel_, &QuickChartItem::clearHover);
    connect(cnrPanel_, &QuickChartItem::hoverMoved, wsPanel_, &QuickChartItem::applyHover);
    connect(cnrPanel_, &QuickChartItem::hoverEnded, wsPanel_, &QuickChartItem::clearHover);
    applyDistRange(); // 按初始参数立好两块面板的范围（面板出生即是可画的完整状态）

    // 底部控件条：每组「上 label + 下并排编辑框」为一列，组间竖线分隔，整体一行。
    // 列宽随 label / 编辑框较宽者自适应 → label 可写得更详细。
    const auto column = [](QWidget *label, std::initializer_list<QWidget *> editors) {
        QFont lf = label->font();
        lf.setBold(true);
        label->setFont(lf); // 提示词加粗
        auto *w = new QWidget;
        auto *gv = new QVBoxLayout(w);
        gv->setContentsMargins(0, 0, 0, 0);
        gv->setSpacing(2);
        gv->addWidget(label);
        auto *ge = new QHBoxLayout;
        ge->setContentsMargins(0, 0, 0, 0);
        for (QWidget *e : editors) ge->addWidget(e);
        gv->addLayout(ge);
        return w;
    };
    const auto sep = [] {
        auto *line = new QFrame;
        line->setFrameShape(QFrame::VLine);
        line->setFrameShadow(QFrame::Sunken);
        return line;
    };
    auto *ctrl = new QWidget;
    auto *hc = new QHBoxLayout(ctrl);
    hc->setContentsMargins(8, 4, 8, 4);
    hc->addWidget(column(dist_.label(), {dist_.slider()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(ws_.label(), {ws_.slider()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(cnr_.label(), {cnr_.slider()}), 1);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->addWidget(new QuickChartHost(root_), 1); // 两块图撑满上方
    v->addWidget(ctrl);
}
