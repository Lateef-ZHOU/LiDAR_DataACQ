#pragma once
#include "qcustomplot.h"

#include <array>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <QDateTime>
#include <QString>

// ============================================================
// GMBAngleChart — 云台角度时间窗滑动图（QCustomPlot，X=时间 / Y=角度）
//
// 四条曲线共用一组时间戳：云台系水平(pan)、俯仰(tilt)，世界系方位(azimuth)、高度(elevation)。
// 纵轴固定 0～360°，横轴固定最近 10 分钟、跟最新一点滑动；**无控件条**，故不分 Base / Panel。
//
// 投喂：append(时刻秒, 四个角)。**距上一次写入 < 0.5 s 整点不收**（2026-09-14 用户裁定：MCZT 回显 200Hz，
//   抽稀只在绘图做，喂斗仍全量）。上一次写入时刻直接读曲线最后一点，不另存一份；时间倒退同样不收。
//   世界角缺席（反解够不着）传 NaN，曲线在该处断开。四条曲线同进同删，下标始终对齐。
// 悬停：吸附到最近的采样点，竖线 + 标签同时显示该时刻的四个值。
// ============================================================
class GMBAngleChart : public QCustomPlot
{
    Q_OBJECT
public:
    explicit GMBAngleChart(QWidget *parent = nullptr);

    // [GUI] 写入一个采样（°）。tSec = 秒（DateTime 轴口径）。距上一次写入 < kMinIntervalSec 则整点不收。
    void append(double tSec, double pan, double tilt, double azimuth, double elevation);

protected:
    void changeEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void applyTheme();
    void onMouseMove(QMouseEvent *event);
    void hideHover();

    // 曲线下标
    static constexpr int kPan = 0;
    static constexpr int kTilt = 1;
    static constexpr int kAzimuth = 2;
    static constexpr int kElevation = 3;
    static constexpr int kCurveCount = 4;

    static constexpr double kWindowSec = 600.0;    // 时间窗 10 分钟
    static constexpr double kMinIntervalSec = 0.5; // 两次写入的最小间隔
    static constexpr double kAngleLo = 0.0;
    static constexpr double kAngleHi = 360.0;

    std::array<QCPGraph *, kCurveCount> graphs_{}; // 由本 QCustomPlot 拥有；四条同 key
    QCPItemStraightLine *vLine_ = nullptr;
    QCPItemText *label_ = nullptr;
};

// ============================================================
// GMBAngleChart — inline 实现（header-only）
// ============================================================

inline GMBAngleChart::GMBAngleChart(QWidget *parent) : QCustomPlot(parent)
{
    // 四条各取一色；云台系实线、世界系虚线。
    const std::array<std::pair<QString, QPen>, kCurveCount> styles{{
        {QStringLiteral("云台水平"), QPen(QColor(30, 144, 255), 1.5)},
        {QStringLiteral("云台俯仰"), QPen(QColor(255, 100, 50), 1.5)},
        {QStringLiteral("世界方位"), QPen(QColor(46, 160, 67), 1.5, Qt::DashLine)},
        {QStringLiteral("世界高度"), QPen(QColor(148, 103, 189), 1.5, Qt::DashLine)},
    }};
    for (int i = 0; i < kCurveCount; ++i)
    {
        graphs_[i] = addGraph(xAxis, yAxis);
        graphs_[i]->setName(styles[i].first);
        graphs_[i]->setPen(styles[i].second);
    }

    auto ticker = QSharedPointer<QCPAxisTickerDateTime>::create();
    ticker->setDateTimeFormat("HH:mm:ss");
    xAxis->setTicker(ticker);
    xAxis->setLabel("时间");
    yAxis->setLabel("角度 (°)");
    yAxis->setRange(kAngleLo, kAngleHi);
    const double now = QDateTime::currentMSecsSinceEpoch() / 1000.0;
    xAxis->setRange(now - kWindowSec, now); // 首点到来前也显示一个完整的窗
    axisRect()->setupFullAxesBox(true);     // 四边 Box，与其他 2D 图一致
    legend->setVisible(true);
    axisRect()->insetLayout()->setInsetAlignment(0, Qt::AlignTop | Qt::AlignRight);

    vLine_ = new QCPItemStraightLine(this);
    vLine_->setVisible(false);
    vLine_->point1->setType(QCPItemPosition::ptPlotCoords);
    vLine_->point2->setType(QCPItemPosition::ptPlotCoords);
    vLine_->point1->setCoords(0, 0);
    vLine_->point2->setCoords(0, 1);

    label_ = new QCPItemText(this);
    label_->setVisible(false);
    label_->setLayer("overlay");
    label_->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
    label_->position->setType(QCPItemPosition::ptAxisRectRatio);
    label_->position->setCoords(0.01, 0.01);
    label_->setTextAlignment(Qt::AlignLeft);
    label_->setPadding(QMargins(4, 2, 4, 2));
    label_->setBrush(QBrush(QColor(30, 30, 30, 200)));
    label_->setPen(Qt::NoPen);
    label_->setColor(Qt::white);
    label_->setFont(QFont("Consolas", 9));

    applyTheme();
    connect(this, &QCustomPlot::mouseMove, this, &GMBAngleChart::onMouseMove);
}

inline void GMBAngleChart::append(const double tSec, const double pan, const double tilt, const double azimuth,
                                  const double elevation)
{
    const auto samples = graphs_[kPan]->data();
    if (!samples->isEmpty() && tSec - (samples->constEnd() - 1)->key < kMinIntervalSec)
        return; // 间隔不足（含时间倒退）：整点不收

    const std::array<double, kCurveCount> values{pan, tilt, azimuth, elevation};
    for (int i = 0; i < kCurveCount; ++i)
    {
        graphs_[i]->addData(tSec, values[i]);
        graphs_[i]->data()->removeBefore(tSec - kWindowSec); // 滑出窗口的旧点（容器头部删除有预留，不整体搬移）
    }
    xAxis->setRange(tSec - kWindowSec, tSec);
    replot(rpQueuedReplot); // 受 0.5 s 间隔所限，每秒至多重绘两次
}

inline void GMBAngleChart::onMouseMove(QMouseEvent *event)
{
    const auto samples = graphs_[kPan]->data();
    if (samples->isEmpty())
    {
        hideHover();
        return;
    }
    // 吸附到最近的采样：findBegin(x, false) = 首个 key ≥ x，再与前一个比远近。
    const double x = xAxis->pixelToCoord(event->pos().x());
    auto it = samples->findBegin(x, false);
    if (it == samples->constEnd())
        --it;
    else if (it != samples->constBegin() && x - (it - 1)->key < it->key - x)
        --it;
    const int index = static_cast<int>(it - samples->constBegin());
    const double key = it->key;

    vLine_->point1->setCoords(key, 0);
    vLine_->point2->setCoords(key, 1);
    QString text = QDateTime::fromMSecsSinceEpoch(qRound64(key * 1000.0)).toString("HH:mm:ss.zzz");
    for (int i = 0; i < kCurveCount; ++i)
    {
        const double v = graphs_[i]->data()->at(index)->value; // 四条同进同删，下标对齐
        text += QString("\n%1  %2").arg(graphs_[i]->name(),
                                        std::isnan(v) ? QStringLiteral("—") : QString::number(v, 'f', 2) + "°");
    }
    label_->setText(text);
    vLine_->setVisible(true);
    label_->setVisible(true);
    replot(rpQueuedReplot);
}

inline void GMBAngleChart::hideHover()
{
    vLine_->setVisible(false);
    label_->setVisible(false);
    replot(rpQueuedReplot);
}

inline void GMBAngleChart::changeEvent(QEvent *event)
{
    QCustomPlot::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
        applyTheme();
}

inline void GMBAngleChart::leaveEvent(QEvent *event)
{
    QCustomPlot::leaveEvent(event);
    hideHover();
}

// 背景 / 轴 / 网格 / 图例随调色板（Base=底色、WindowText=前景），box + 虚线网格风格与其他 2D 图一致。
inline void GMBAngleChart::applyTheme()
{
    const QPalette pal = palette();
    const QColor bg = pal.color(QPalette::Base);
    const QColor fg = pal.color(QPalette::WindowText);
    const QColor gridColor(qRound(bg.red() * 0.55 + fg.red() * 0.45), qRound(bg.green() * 0.55 + fg.green() * 0.45),
                           qRound(bg.blue() * 0.55 + fg.blue() * 0.45));

    setBackground(QBrush(bg));
    for (auto *axis : {xAxis, yAxis, xAxis2, yAxis2})
    {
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
    legend->setBrush(QBrush(bg));
    legend->setBorderPen(QPen(fg));
    legend->setTextColor(fg);
    vLine_->setPen(QPen(fg, 1, Qt::DashLine));
    replot();
}
