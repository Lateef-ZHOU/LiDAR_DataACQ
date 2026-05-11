#include "QCP2DBase.h"
#include <numeric>

QCP2DBase::QCP2DBase(const QCP2DConfig &cfg, const QCP2DRange &wsRange, const QCP2DRange &cnrRange,
                     QWidget *parent) : QWidget(parent),
                                        cfg_(cfg) {
    const int N = cfg_.rowCount;
    const double d = cfg_.distPerBin;

    // ── 左：WS ──────────────────────────────────────────────────
    wsPlot_ = new QCustomPlot(this);
    wsCurve_ = new QCPCurve(wsPlot_->xAxis, wsPlot_->yAxis);
    wsCurveIdx_.resize(N);
    std::iota(wsCurveIdx_.begin(), wsCurveIdx_.end(), 0.0);
    wsHeightIdx_.resize(N);
    for (int k = 0; k < N; ++k) wsHeightIdx_[k] = (k + 1) * d;

    setupPlot(wsPlot_, wsCurve_, QColor(30, 144, 255), true);
    setupCrosshair(wsPlot_);
    wsCurve_->setData(wsCurveIdx_, QVector<double>(N, 0.0), wsHeightIdx_, true);
    updateWSRange(wsRange.dataMin, wsRange.dataMax);
    updateDistRange(0, 0);
    ApplyTheme(wsPlot_);
    connect(wsPlot_, &QCustomPlot::mouseMove, wsPlot_,
            [this](const QMouseEvent *e) { updateCrosshair(wsPlot_, wsCurve_, e); });

    // ── 右：CNR ─────────────────────────────────────────────────
    cnrPlot_ = new QCustomPlot(this);
    cnrCurve_ = new QCPCurve(cnrPlot_->xAxis, cnrPlot_->yAxis);
    cnrCurveIdx_.resize(N);
    std::iota(cnrCurveIdx_.begin(), cnrCurveIdx_.end(), 0.0);
    cnrHeightIdx_.resize(N);
    for (int k = 0; k < N; ++k) cnrHeightIdx_[k] = (k + 1) * d;

    setupPlot(cnrPlot_, cnrCurve_, QColor(255, 100, 50), false);
    setupCrosshair(cnrPlot_);
    cnrCurve_->setData(cnrCurveIdx_, QVector<double>(N, 0.0), cnrHeightIdx_, true);
    updateCNRRange(cnrRange.dataMin, cnrRange.dataMax);
    updateDistRange(0, 0);
    ApplyTheme(cnrPlot_);
    connect(cnrPlot_, &QCustomPlot::mouseMove, cnrPlot_, [this](const QMouseEvent *e) {
        updateCrosshair(cnrPlot_, cnrCurve_, e);
    });

    layout_ = new QHBoxLayout(this);
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(0);
    layout_->addWidget(wsPlot_);
    layout_->addWidget(cnrPlot_);
}

void QCP2DBase::setupPlot(QCustomPlot *plot, QCPCurve *curve, const QColor &color, const bool yOnLeft) {
    plot->axisRect()->setupFullAxesBox(true);
    curve->setPen(QPen(color, 1.5));
    curve->setScatterStyle(QCPScatterStyle::ssNone);
    if (yOnLeft) {
        plot->yAxis2->setTickLabels(false);
        plot->yAxis->setTickLabels(true);
        plot->yAxis->setLabel("Height (m)");
    } else {
        plot->yAxis->setTickLabels(false);
        plot->yAxis2->setTickLabels(true);
        plot->yAxis2->setLabel("Height (m)");
    }
}

void QCP2DBase::setupCrosshair(QCustomPlot *plot) {
    const QPen dashPen(QColor(160, 160, 160), 1, Qt::DashLine);

    auto *hLine = new QCPItemStraightLine(plot);
    hLine->setPen(dashPen);
    hLine->setVisible(false);
    hLine->point1->setType(QCPItemPosition::ptPlotCoords);
    hLine->point2->setType(QCPItemPosition::ptPlotCoords);
    hLine->point1->setCoords(0, 0);
    hLine->point2->setCoords(1, 0);
    hLine->setProperty("cross_hLine", QVariant::fromValue(reinterpret_cast<quintptr>(hLine)));

    auto *marker = new QCPItemEllipse(plot);
    marker->setPen(dashPen);
    marker->setBrush(Qt::NoBrush);
    marker->setVisible(false);
    marker->topLeft->setType(QCPItemPosition::ptPlotCoords);
    marker->bottomRight->setType(QCPItemPosition::ptPlotCoords);
    marker->topLeft->setCoords(0, 0);
    marker->bottomRight->setCoords(0, 0);
    marker->setProperty("cross_marker", QVariant::fromValue(reinterpret_cast<quintptr>(marker)));

    auto *label = new QCPItemText(plot);
    label->setVisible(false);
    label->setLayer("overlay");
    label->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
    label->position->setType(QCPItemPosition::ptAxisRectRatio);
    label->position->setCoords(0.01, 0.01);
    label->setPadding(QMargins(4, 2, 4, 2));
    label->setBrush(QBrush(QColor(30, 30, 30, 200)));
    label->setPen(Qt::NoPen);
    label->setColor(Qt::white);
    label->setFont(QFont("Consolas", 9));
    label->setProperty("cross_label", QVariant::fromValue(reinterpret_cast<quintptr>(label)));
}

void QCP2DBase::updateCrosshair(QCustomPlot *plot, QCPCurve *curve, const QMouseEvent *event) {
    const int N = cfg_.rowCount;
    const double dist = cfg_.distPerBin;
    const int row = qBound(0, qRound(plot->yAxis->pixelToCoord(event->pos().y()) / dist) - 1, N - 1);
    applyCrosshair(row);
    emit rowHovered(row);
}

void QCP2DBase::applyCrosshair(int row) {
    auto showOn = [&](QCustomPlot *plot, QCPCurve *curve, int r) {
        if (r < 0) {
            hideCrosshair(plot);
            return;
        }
        const double curveX = curve->data()->at(r)->key;
        const double curveY = (r + 1) * cfg_.distPerBin;

        auto *hLine = plot->findChild<QCPItemStraightLine *>();
        auto *marker = plot->findChild<QCPItemEllipse *>();
        auto *label = plot->findChild<QCPItemText *>();
        if (!hLine || !marker || !label) return;

        hLine->point1->setCoords(0, curveY);
        hLine->point2->setCoords(1, curveY);

        const double rx = 5.0 * plot->xAxis->range().size() / plot->axisRect()->width();
        const double ry = 5.0 * plot->yAxis->range().size() / plot->axisRect()->height();
        marker->topLeft->setCoords(curveX - rx, curveY + ry);
        marker->bottomRight->setCoords(curveX + rx, curveY - ry);

        label->setText(QString("x = %1\ny = %2 m").arg(curveX, 0, 'f', 3).arg(curveY, 0, 'f', 0));
        hLine->setVisible(true);
        marker->setVisible(true);
        label->setVisible(true);
        plot->replot(QCustomPlot::rpQueuedReplot);
    };
    showOn(wsPlot_, wsCurve_, row);
    showOn(cnrPlot_, cnrCurve_, row);
}

void QCP2DBase::hideCrosshair(QCustomPlot *plot) {
    for (auto *item: plot->findChildren<QCPAbstractItem *>()) item->setVisible(false);
    plot->replot(QCustomPlot::rpQueuedReplot);
}

void QCP2DBase::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        ApplyTheme(wsPlot_);
        ApplyTheme(cnrPlot_);
    }
}

void QCP2DBase::updateWS(const std::shared_ptr<const QVector<double>> &data) {
    wsCurve_->setData(wsCurveIdx_, *data, wsHeightIdx_, true);
    wsPlot_->replot(QCustomPlot::rpQueuedReplot);
}

void QCP2DBase::updateCNR(const std::shared_ptr<const QVector<double>> &data) {
    cnrCurve_->setData(cnrCurveIdx_, *data, cnrHeightIdx_, true);
    cnrPlot_->replot(QCustomPlot::rpQueuedReplot);
}

void QCP2DBase::updateDistRange(const int distMin, const int distMax) {
    auto setY = [&](QCustomPlot *plot) {
        if (distMin == distMax) plot->yAxis->setRange(0, cfg_.rowCount);
        else plot->yAxis->setRange(distMin, distMax);
    };
    setY(wsPlot_);
    setY(cnrPlot_);
    wsPlot_->replot(QCustomPlot::rpQueuedReplot);
    cnrPlot_->replot(QCustomPlot::rpQueuedReplot);
}

void QCP2DBase::updateWSRange(const int dataMin, const int dataMax) {
    if (dataMin == dataMax) {
        bool found;
        const QCPRange r = wsCurve_->data()->keyRange(found);
        if (found) {
            const double m = qMax(r.size() * 0.1, 0.5);
            wsPlot_->xAxis->setRange(r.lower - m, r.upper + m);
        }
    } else { wsPlot_->xAxis->setRange(dataMin, dataMax); }
    wsPlot_->replot(QCustomPlot::rpQueuedReplot);
}

void QCP2DBase::updateCNRRange(const int dataMin, const int dataMax) {
    if (dataMin == dataMax) {
        bool found;
        const QCPRange r = cnrCurve_->data()->keyRange(found);
        if (found) {
            const double m = qMax(r.size() * 0.1, 0.5);
            cnrPlot_->xAxis->setRange(r.lower - m, r.upper + m);
        }
    } else { cnrPlot_->xAxis->setRange(dataMin, dataMax); }
    cnrPlot_->replot(QCustomPlot::rpQueuedReplot);
}

void QCP2DBase::ApplyTheme(QCustomPlot *plot) {
    const QPalette pal = plot->palette();
    const QColor bg = pal.color(QPalette::Base);
    const QColor fg = pal.color(QPalette::WindowText);
    const QColor gridColor(qRound(bg.red() * 0.55 + fg.red() * 0.45), qRound(bg.green() * 0.55 + fg.green() * 0.45),
                           qRound(bg.blue() * 0.55 + fg.blue() * 0.45));

    plot->setBackground(QBrush(bg));
    for (auto *axis: {plot->xAxis, plot->yAxis, plot->xAxis2, plot->yAxis2}) {
        axis->setBasePen(QPen(fg));
        axis->setTickPen(QPen(fg));
        axis->setSubTickPen(QPen(fg));
        axis->setTickLabelColor(fg);
        axis->setLabelColor(fg);
    }
    plot->xAxis->grid()->setPen(QPen(gridColor, 1, Qt::DashLine));
    plot->yAxis->grid()->setPen(QPen(gridColor, 1, Qt::DashLine));
    plot->xAxis->grid()->setZeroLinePen(Qt::NoPen);
    plot->yAxis->grid()->setZeroLinePen(Qt::NoPen);

    const QPen crossPen(fg, 1, Qt::DashLine);
    for (auto *item: plot->findChildren<QCPAbstractItem *>()) item->setPen(crossPen);

    plot->replot();
}
