#include "QCP2DBase.h"
#include "Params/RangeForLineEdit.h"
#include <numeric>

// ============================================================
// QCP2DPanel
// ============================================================

QCP2DPanel::QCP2DPanel(const int &rowCount, const double &distPerBin, const QColor &curveColor, const bool &yOnLeft,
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

    connect(this, &QCustomPlot::mouseMove, this, [this](const QMouseEvent *e) {
        const int row = qBound(0, qRound(yAxis->pixelToCoord(e->pos().y()) / distPerBin_) - 1, rowCount_ - 1);
        applyCrosshair(row);
        emit rowHovered(row);
    });
}

void QCP2DPanel::setupCrosshair() {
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

void QCP2DPanel::updateData(const std::shared_ptr<const QVector<double>> &data) {
    curve_->setData(curveIdx_, *data, heightIdx_, true);
    replot(rpQueuedReplot);
}

void QCP2DPanel::setDataRange(const int &dataMin, const int &dataMax) {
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

void QCP2DPanel::setDistRange(const int &distMin, const int &distMax) {
    if (distMin == distMax) { yAxis->setRange(0, rowCount_ * distPerBin_); } else { yAxis->setRange(distMin, distMax); }
    replot(rpQueuedReplot);
}

void QCP2DPanel::applyCrosshair(const int &row) {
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

void QCP2DPanel::hideCrosshair() {
    hLine_->setVisible(false);
    marker_->setVisible(false);
    label_->setVisible(false);
    replot(rpQueuedReplot);
}

void QCP2DPanel::changeEvent(QEvent *event) {
    QCustomPlot::changeEvent(event);
    if (event->type() != QEvent::PaletteChange) { return; }
    applyTheme();
}

void QCP2DPanel::leaveEvent(QEvent *event) {
    QCustomPlot::leaveEvent(event);
    hideCrosshair();
    emit rowHovered(-1);
}

void QCP2DPanel::applyTheme() {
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

// ============================================================
// QCP2DBase
// ============================================================

QCP2DBase::QCP2DBase(const QCP2DConfig &cfg, const IntRangeForLineEdit &distRange, const IntRangeForLineEdit &wsRange,
                     const IntRangeForLineEdit &cnrRange, QWidget *parent) : QWidget(parent) {
    wsPanel_ = new QCP2DPanel(cfg.rowCount, cfg.distPerBin, QColor(30, 144, 255), true);
    cnrPanel_ = new QCP2DPanel(cfg.rowCount, cfg.distPerBin, QColor(255, 100, 50), false);

    wsPanel_->setDataRange(wsRange.lower(), wsRange.upper());
    wsPanel_->setDistRange(distRange.lower(), distRange.upper());
    cnrPanel_->setDataRange(cnrRange.lower(), cnrRange.upper());
    cnrPanel_->setDistRange(distRange.lower(), distRange.upper());

    connect(&distRange, &IntRangeForLineEdit::rangeEdited, this, &QCP2DBase::setDistRange);
    connect(&wsRange, &IntRangeForLineEdit::rangeEdited, this, &QCP2DBase::setWSRange);
    connect(&cnrRange, &IntRangeForLineEdit::rangeEdited, this, &QCP2DBase::setCNRRange);
    connect(wsPanel_, &QCP2DPanel::rowHovered, cnrPanel_, &QCP2DPanel::applyCrosshair);
    connect(cnrPanel_, &QCP2DPanel::rowHovered, wsPanel_, &QCP2DPanel::applyCrosshair);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(wsPanel_);
    layout->addWidget(cnrPanel_);
}
