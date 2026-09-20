#pragma once
#include "qcustomplot.h"

#include <functional>
#include <initializer_list>
#include <QFrame>
#include <QHBoxLayout>
#include <QShowEvent>
#include <QVBoxLayout>

#include "Params/RangeForSlider.h"

// ============================================================
// QCP2DConfig
// ============================================================
struct QCP2DConfig {
    int rowCount;
    double distPerBin;
};

// ============================================================
// QCP2DPanel — 单通道 QCP 面板
//
// 封装一条 QCPGraph（竖轴写法：key = 高度走 yAxis、value = 数据走 xAxis）+ crosshair + 主题。
// yOnLeft=true 时 y 轴标签在左（WS），false 在右（CNR）。
// 鼠标悬停通过信号 rowHovered 上报，供母布局联动。
// ============================================================
class QCP2DPanel : public QCustomPlot {
    Q_OBJECT public:
    explicit QCP2DPanel(const int &rowCount, const double &distPerBin, const QColor &curveColor, const bool &yOnLeft,
                        QWidget *parent = nullptr);

    // 数据、范围、重绘三件事分开，由 QCP2DBase 自由组合（2026-09-14）。重绘直接用继承来的 QCustomPlot::replot，不另包一层。
    void setData(const QVector<double> &data);                   // 原地只写变化的那一列，不重绘
    void setRange(int distLo, int distHi, int valLo, int valHi); // 只设两轴范围，不重绘（范围由上层传入，本类不存）
    void applyCrosshair(const int &row);

signals:
    void rowHovered(const int &row);

protected:
    void changeEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void setupCrosshair();
    void hideCrosshair();
    void applyTheme();
    void onMouseMove(QMouseEvent *event);

    int rowCount_;
    double distPerBin_;
    QCPGraph *graph_ = nullptr;
    QCPItemStraightLine *hLine_ = nullptr;
    QCPItemEllipse *marker_ = nullptr;
    QCPItemText *label_ = nullptr;
};

// ============================================================
// QCP2DPanel — inline 实现（合并自 QCP2DBase.cpp，header-only）
// ============================================================

inline QCP2DPanel::QCP2DPanel(const int &rowCount, const double &distPerBin, const QColor &curveColor, const bool &yOnLeft,
                       QWidget *parent) : QCustomPlot(parent),
                                          rowCount_(rowCount),
                                          distPerBin_(distPerBin) {
    // **竖轴写法**（2026-09-14）：QCPGraph 的 key 轴可以是竖轴——key = 高度（天然升序、即排序键）走 yAxis，
    // value = 本帧数据走 xAxis，控件不必旋转。从前用 QCPCurve 每点多存一列序号 t 只为排序。
    graph_ = new QCPGraph(yAxis, xAxis);
    // 高度出生即定，只在此建一次；此后每帧只改 value（见 setData）。
    QVector<double> heights(rowCount_);
    for (int k = 0; k < rowCount_; ++k) { heights[k] = k * distPerBin_; }

    axisRect()->setupFullAxesBox(true);
    graph_->setPen(QPen(curveColor, 1.5));
    graph_->setScatterStyle(QCPScatterStyle::ssNone);
    if (yOnLeft) {
        yAxis2->setTickLabels(false);
        yAxis->setTickLabels(true);
        yAxis->setLabel("Height (m)");
    } else {
        yAxis->setTickLabels(false);
        yAxis2->setTickLabels(true);
        yAxis2->setLabel("Height (m)");
    }
    setupCrosshair();
    graph_->setData(heights, QVector<double>(rowCount_, 0.0), true);
    applyTheme();

    connect(this, &QCustomPlot::mouseMove, this, &QCP2DPanel::onMouseMove);
}

inline void QCP2DPanel::setupCrosshair() {
    const QPen dashPen(QColor(160, 160, 160), 1, Qt::DashLine);

    hLine_ = new QCPItemStraightLine(this);
    hLine_->setPen(dashPen);
    hLine_->setVisible(false);
    hLine_->point1->setType(QCPItemPosition::ptPlotCoords);
    hLine_->point2->setType(QCPItemPosition::ptPlotCoords);
    hLine_->point1->setCoords(0, 0);
    hLine_->point2->setCoords(1, 0);

    marker_ = new QCPItemEllipse(this);
    marker_->setPen(dashPen);
    marker_->setBrush(Qt::NoBrush);
    marker_->setVisible(false);
    marker_->topLeft->setType(QCPItemPosition::ptPlotCoords);
    marker_->bottomRight->setType(QCPItemPosition::ptPlotCoords);
    marker_->topLeft->setCoords(0, 0);
    marker_->bottomRight->setCoords(0, 0);

    label_ = new QCPItemText(this);
    label_->setVisible(false);
    label_->setLayer("overlay");
    label_->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
    label_->position->setType(QCPItemPosition::ptAxisRectRatio);
    label_->position->setCoords(0.01, 0.01);
    label_->setPadding(QMargins(4, 2, 4, 2));
    label_->setBrush(QBrush(QColor(30, 30, 30, 200)));
    label_->setPen(Qt::NoPen);
    label_->setColor(Qt::white);
    label_->setFont(QFont("Consolas", 9));
}

// **原地只写 value 一列**（2026-09-14）：每帧 setData(keys, values) 会整容器重建——不变的高度连同数据一起重拷，
// 外加一次容器重分配。QCPGraph 的排序键是 key（高度），改 value 不动顺序，故直接写；QCP 持自己的一份数据
// 是库的形制，这一列的写入是唯一省不掉的。重绘由上层调 replot。
// **尺寸不对整帧不收**（与 VTK3DPanel::setData 统一）：从前按短者截断，短帧会留下上一帧的尾巴、拼出一条新旧混杂的曲线。
inline void QCP2DPanel::setData(const QVector<double> &data) {
    if (data.size() != rowCount_) return;
    auto it = graph_->data()->begin();
    for (const double v : data) (it++)->value = v;
}

// 范围全由上层（QCP2DBase 读参数）传入，本类不缓存 range、不做自适应、不向上回报。重绘由上层调 replot。
inline void QCP2DPanel::setRange(const int distLo, const int distHi, const int valLo, const int valHi) {
    xAxis->setRange(valLo, valHi);   // 值轴（WS / CNR）
    yAxis->setRange(distLo, distHi); // 距离 / 高度轴
}

inline void QCP2DPanel::applyCrosshair(const int &row) {
    if (row < 0) {
        hideCrosshair();
        return;
    }
    const double curveX = graph_->data()->at(row)->value;
    const double curveY = row * distPerBin_; // 第 k 门从 0 起，高度 k × distPerBin，与曲线构造同一口径

    hLine_->point1->setCoords(0, curveY);
    hLine_->point2->setCoords(1, curveY);

    const double rx = 5.0 * xAxis->range().size() / axisRect()->width();
    const double ry = 5.0 * yAxis->range().size() / axisRect()->height();
    marker_->topLeft->setCoords(curveX - rx, curveY + ry);
    marker_->bottomRight->setCoords(curveX + rx, curveY - ry);

    label_->setText(QString("x = %1\ny = %2 m").arg(curveX, 0, 'f', 3).arg(curveY, 0, 'f', 0));
    hLine_->setVisible(true);
    marker_->setVisible(true);
    label_->setVisible(true);
    replot(rpQueuedReplot);
}

inline void QCP2DPanel::hideCrosshair() {
    hLine_->setVisible(false);
    marker_->setVisible(false);
    label_->setVisible(false);
    replot(rpQueuedReplot);
}

inline void QCP2DPanel::changeEvent(QEvent *event) {
    QCustomPlot::changeEvent(event);
    if (event->type() != QEvent::PaletteChange) { return; }
    applyTheme();
}

inline void QCP2DPanel::leaveEvent(QEvent *event) {
    QCustomPlot::leaveEvent(event);
    hideCrosshair();
    emit rowHovered(-1);
}

inline void QCP2DPanel::applyTheme() {
    const QPalette pal = palette();
    const QColor bg = pal.color(QPalette::Base);
    const QColor fg = pal.color(QPalette::WindowText);
    const QColor gridColor(qRound(bg.red() * 0.55 + fg.red() * 0.45), qRound(bg.green() * 0.55 + fg.green() * 0.45),
                           qRound(bg.blue() * 0.55 + fg.blue() * 0.45));

    setBackground(QBrush(bg));
    for (auto *axis: {xAxis, yAxis, xAxis2, yAxis2}) {
        axis->setBasePen(QPen(fg));
        axis->setTickPen(QPen(fg));
        axis->setSubTickPen(QPen(fg));
        axis->setTickLabelColor(fg);
        axis->setLabelColor(fg);
    }
    xAxis->grid()->setPen(QPen(gridColor, 1, Qt::DashLine));
    yAxis->grid()->setPen(QPen(gridColor, 1, Qt::DashLine));
    xAxis->grid()->setZeroLinePen(Qt::NoPen);
    yAxis->grid()->setZeroLinePen(Qt::NoPen);

    const QPen crossPen(fg, 1, Qt::DashLine);
    hLine_->setPen(crossPen);
    marker_->setPen(crossPen);
    replot();
}

inline void QCP2DPanel::onMouseMove(QMouseEvent *event) {
    const int row = qBound(0, qRound(yAxis->pixelToCoord(event->pos().y()) / distPerBin_), rowCount_ - 1);
    applyCrosshair(row);
    emit rowHovered(row);
}

// ============================================================
// QCP2DBase — WS + CNR 双视图 + 底部控件条（自包含绘图模块）
//
// IS-A QWidget：竖直排列 [ (WS|CNR 两 QCP2DPanel 并排) 撑满 + 底部控件条(距离/风速/CNR 区间) ]。
// **自持区间参数**（原先由 PLTDock 外部传入并连线，现融进本类：拥有 dist_/ws_/cnr_，ctor 内自连到两
// 面板的 setter）。上层只 new 出来摆进中央区、拿 updateWS/updateCNR 喂数据，不再 buildTab/connect。
// crosshair 两面板联动。控件排在最下方（overlay 首步：图满上、控件贴底）。
// ============================================================
class QCP2DBase : public QWidget {
    Q_OBJECT public:
    QCP2DBase(const QCP2DConfig &cfg, int distMin, int distMax, int wsMin, int wsMax,
              int cnrMin, int cnrMax, const std::function<void(const QString &)> &m, QWidget *parent = nullptr);

public slots:
    // 同步方法：必须在 GUI 线程调用。跨线程 hop 由调用方负责。
    // 数据到达 = 换 data + 重绘；范围没变，不必重设（递交形：COW 份额按值）。
    void updateWS(const QVector<double> data) {
        wsPanel_->setData(data);
        redraw(wsPanel_);
    }
    void updateCNR(const QVector<double> data) {
        cnrPanel_->setData(data);
        redraw(cnrPanel_);
    }

protected:
    // **不可见就不重画**（2026-09-20）：设备页没显示时照样每帧重画纯属白算，设备一多就是几倍的浪费。
    // 隐藏期间只记一个脏标志，切回来补画一次。（角度图早有这条，另外三张图一直漏着。）
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        if (!stale_) return;
        stale_ = false;
        wsPanel_->replot(QCustomPlot::rpQueuedReplot);
        cnrPanel_->replot(QCustomPlot::rpQueuedReplot);
    }

private:
    // 范围变了：读当前参数 → 设面板范围 → 重绘。范围真源只此一份（参数对象），面板不留副本、
    // 不回报 → 结构上无 panel→控制 的反向边，杜绝「数据改范围→范围触发重绘→再改范围」的环。
    // rangeEdited(int,int) → 无参槽（Qt 允许信号实参多于槽）；receiver=this → 析构自动断连。
    void applyWSRange() {
        wsPanel_->setRange(dist_.lower(), dist_.upper(), ws_.lower(), ws_.upper());
        redraw(wsPanel_);
    }
    void applyCNRRange() {
        cnrPanel_->setRange(dist_.lower(), dist_.upper(), cnr_.lower(), cnr_.upper());
        redraw(cnrPanel_);
    }
    void applyDistRange() { applyWSRange(); applyCNRRange(); } // 距离范围两图共用，改动同刷

    // 见 showEvent 的注
    void redraw(QCP2DPanel *panel) {
        if (isVisible()) panel->replot(QCustomPlot::rpQueuedReplot);
        else stale_ = true;
    }

    IntRangeForSlider dist_, ws_, cnr_; // 自持区间参数（声明在面板指针之前，ctor 体内先用）
    QCP2DPanel *wsPanel_;
    QCP2DPanel *cnrPanel_;
    bool stale_ = false; // 隐藏期间来过新数据 / 新范围，切回可见时补画
};

// ============================================================
// QCP2DBase — inline 实现（合并自 QCP2DBase.cpp，header-only）
// ============================================================

inline QCP2DBase::QCP2DBase(const QCP2DConfig &cfg, const int distMin, const int distMax, const int wsMin,
                            const int wsMax, const int cnrMin, const int cnrMax,
                            const std::function<void(const QString &)> &m, QWidget *parent)
    : QWidget(parent),
      dist_("距离范围", distMin, distMax, m),
      ws_("风速范围", wsMin, wsMax, wsMin, wsMax, m),
      cnr_("CNR 范围", cnrMin, cnrMax, cnrMin, cnrMax, m) {
    wsPanel_ = new QCP2DPanel(cfg.rowCount, cfg.distPerBin, QColor(30, 144, 255), true);
    cnrPanel_ = new QCP2DPanel(cfg.rowCount, cfg.distPerBin, QColor(255, 100, 50), false);

    connect(&dist_, &IntRangeForSlider::rangeEdited, this, &QCP2DBase::applyDistRange);
    connect(&ws_, &IntRangeForSlider::rangeEdited, this, &QCP2DBase::applyWSRange);
    connect(&cnr_, &IntRangeForSlider::rangeEdited, this, &QCP2DBase::applyCNRRange);
    connect(wsPanel_, &QCP2DPanel::rowHovered, cnrPanel_, &QCP2DPanel::applyCrosshair);
    connect(cnrPanel_, &QCP2DPanel::rowHovered, wsPanel_, &QCP2DPanel::applyCrosshair);
    // **初始化两边各做一次**（2026-09-14 用户裁定，与 VTK3DBase 同形）：面板构造体已自己立好零值曲线；
    // 本类作为调整方，再按初始参数推一次数据（零值）与范围，并重绘。
    const QVector<double> zeros(cfg.rowCount, 0.0);
    wsPanel_->setData(zeros);
    cnrPanel_->setData(zeros);
    applyDistRange();

    // 两图并排（撑满上方）
    auto *plotRow = new QWidget;
    auto *h = new QHBoxLayout(plotRow);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    h->addWidget(wsPanel_);
    h->addWidget(cnrPanel_);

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
    v->addWidget(plotRow, 1);
    v->addWidget(ctrl);
}
