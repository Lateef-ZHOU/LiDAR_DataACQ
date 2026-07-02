#pragma once
#include "qcustomplot.h"

#include <functional>
#include <initializer_list>
#include <numeric>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>

#include "Params/RangeForLineEdit.h"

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
// 封装一条 QCPCurve + crosshair + 主题。
// yOnLeft=true 时 y 轴标签在左（WS），false 在右（CNR）。
// 鼠标悬停通过信号 rowHovered 上报，供母布局联动。
// ============================================================
class QCP2DPanel : public QCustomPlot {
    Q_OBJECT public:
    explicit QCP2DPanel(const int &rowCount, const double &distPerBin, const QColor &curveColor, const bool &yOnLeft,
                        QWidget *parent = nullptr);

    void updateData(const std::shared_ptr<const QVector<double>> &data);
    void setDataRange(const int &dataMin, const int &dataMax);
    void setDistRange(const int &distMin, const int &distMax);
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
    QCPCurve *curve_ = nullptr;
    QVector<double> curveIdx_, heightIdx_;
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
    curve_ = new QCPCurve(xAxis, yAxis);
    curveIdx_.resize(rowCount_);
    std::iota(curveIdx_.begin(), curveIdx_.end(), 0.0);
    heightIdx_.resize(rowCount_);
    for (int k = 0; k < rowCount_; ++k) { heightIdx_[k] = k * distPerBin_; }

    axisRect()->setupFullAxesBox(true);
    curve_->setPen(QPen(curveColor, 1.5));
    curve_->setScatterStyle(QCPScatterStyle::ssNone);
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
    curve_->setData(curveIdx_, QVector<double>(rowCount_, 0.0), heightIdx_, true);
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

inline void QCP2DPanel::updateData(const std::shared_ptr<const QVector<double>> &data) {
    curve_->setData(curveIdx_, *data, heightIdx_, true);
    replot(rpQueuedReplot);
}

inline void QCP2DPanel::setDataRange(const int &dataMin, const int &dataMax) {
    if (dataMin == dataMax) {
        bool found;
        const QCPRange r = curve_->data()->keyRange(found);
        if (found) {
            const double m = qMax(r.size() * 0.1, 0.5);
            xAxis->setRange(r.lower - m, r.upper + m);
        }
    } else { xAxis->setRange(dataMin, dataMax); }
    replot(rpQueuedReplot);
}

inline void QCP2DPanel::setDistRange(const int &distMin, const int &distMax) {
    if (distMin == distMax) { yAxis->setRange(0, rowCount_ * distPerBin_); } else { yAxis->setRange(distMin, distMax); }
    replot(rpQueuedReplot);
}

inline void QCP2DPanel::applyCrosshair(const int &row) {
    if (row < 0) {
        hideCrosshair();
        return;
    }
    const double curveX = curve_->data()->at(row)->key;
    const double curveY = (row + 1) * distPerBin_;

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
    const int row = qBound(0, qRound(yAxis->pixelToCoord(event->pos().y()) / distPerBin_) - 1, rowCount_ - 1);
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
    void updateWS(const std::shared_ptr<const QVector<double>> &data) const { wsPanel_->updateData(data); }
    void updateCNR(const std::shared_ptr<const QVector<double>> &data) const { cnrPanel_->updateData(data); }

    void setDistRange(const int &distMin, const int &distMax) const {
        wsPanel_->setDistRange(distMin, distMax);
        cnrPanel_->setDistRange(distMin, distMax);
    }
    void setWSRange(const int &dataMin, const int &dataMax) const { wsPanel_->setDataRange(dataMin, dataMax); }
    void setCNRRange(const int &dataMin, const int &dataMax) const { cnrPanel_->setDataRange(dataMin, dataMax); }

private:
    IntRangeForLineEdit dist_, ws_, cnr_; // 自持区间参数（声明在面板指针之前，ctor 体内先用）
    QCP2DPanel *wsPanel_;
    QCP2DPanel *cnrPanel_;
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

    wsPanel_->setDataRange(ws_.lower(), ws_.upper());
    wsPanel_->setDistRange(dist_.lower(), dist_.upper());
    cnrPanel_->setDataRange(cnr_.lower(), cnr_.upper());
    cnrPanel_->setDistRange(dist_.lower(), dist_.upper());

    connect(&dist_, &IntRangeForLineEdit::rangeEdited, this, &QCP2DBase::setDistRange);
    connect(&ws_, &IntRangeForLineEdit::rangeEdited, this, &QCP2DBase::setWSRange);
    connect(&cnr_, &IntRangeForLineEdit::rangeEdited, this, &QCP2DBase::setCNRRange);
    connect(wsPanel_, &QCP2DPanel::rowHovered, cnrPanel_, &QCP2DPanel::applyCrosshair);
    connect(cnrPanel_, &QCP2DPanel::rowHovered, wsPanel_, &QCP2DPanel::applyCrosshair);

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
    hc->addWidget(column(dist_.label(), {dist_.lowerEdit(), dist_.upperEdit()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(ws_.label(), {ws_.lowerEdit(), ws_.upperEdit()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(cnr_.label(), {cnr_.lowerEdit(), cnr_.upperEdit()}), 1);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->addWidget(plotRow, 1);
    v->addWidget(ctrl);
}
