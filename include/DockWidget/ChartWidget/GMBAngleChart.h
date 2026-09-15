#pragma once
#include "qcustomplot.h"

#include <algorithm>
#include <array>
#include <functional>
#include <QElapsedTimer>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <QDateTime>
#include <QString>
#include <QFont>
#include <QFontDatabase>
#include <QGridLayout>
#include <QLabel>
#include <QWidget>

// ============================================================
// GMBAngleChart — 云台角度时间窗滑动图（QCustomPlot，X=时间 / Y=角度）
//
// 四条曲线共用一组时间戳：云台系水平(pan)、俯仰(tilt)，世界系方位(azimuth)、高度(elevation)。
// 纵轴固定 0～360°，横轴固定最近 10 分钟、跟最新一点滑动；**无控件条**，故不分 Base / Panel。
//
// 投喂：append(时刻秒, 四个角)，来一点收一点、每点重绘一次。**抽稀由投喂方在跨线程投递之前做**
//   （2026-09-14 用户裁定：GMBDevice 常态灶每 0.5 s 至多投一次；从前在本类里丢点，200Hz 的投递与换算白做）。
//   世界角缺席（反解够不着）传 NaN，曲线在该处断开。四条曲线同进同删，下标始终对齐。
// 悬停：吸附到最近的采样点，竖线 + 标签同时显示该时刻的四个值。
// **重画耗时统计**（2026-09-15 实机卡顿排查）：接 beforeReplot / afterReplot 自己计时，每 kStatWindowMs 汇总一行
//   （次数 / 平均 / 最长 / 每线点数）交回调记日志——本层对设备日志零认知，回调由持有方（云台族层）给。
// ============================================================
class GMBAngleChart : public QCustomPlot
{
    Q_OBJECT
public:
    // showMsg = 消息回调（重画耗时统计写这里；空 = 不记）。
    explicit GMBAngleChart(std::function<void(const QString &)> showMsg, QWidget *parent = nullptr);

    // [GUI] 写入一个采样（°）。tSec = 秒（DateTime 轴口径）。不限频——频率由投喂方控制。
    void append(double tSec, double pan, double tilt, double azimuth, double elevation);

signals:
    // [GUI] 一个采样已写入（参数同 append）。设备页的实时角度读数接它——实时信息与角度图同一条通路。
    void appended(double tSec, double pan, double tilt, double azimuth, double elevation);

protected:
    void changeEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void applyTheme();
    void onMouseMove(QMouseEvent *event);
    void hideHover();
    void onBeforeReplot();
    void onAfterReplot();

    // 曲线下标
    static constexpr int kPan = 0;
    static constexpr int kTilt = 1;
    static constexpr int kAzimuth = 2;
    static constexpr int kElevation = 3;
    static constexpr int kCurveCount = 4;

    static constexpr double kWindowSec = 600.0; // 时间窗 10 分钟
    static constexpr double kAngleLo = 0.0;
    static constexpr double kAngleHi = 360.0;
    static constexpr qint64 kStatWindowMs = 10000; // 重画耗时每 10 s 汇总一次

    std::array<QCPGraph *, kCurveCount> graphs_{}; // 由本 QCustomPlot 拥有；四条同 key
    QCPItemStraightLine *vLine_ = nullptr;
    QCPItemText *label_ = nullptr;
    bool stale_ = false; // 隐藏期间来过新点、还没重画（切回可见时补画一次）

    // 重画耗时统计（[主]；见类注）
    const std::function<void(const QString &)> showMsg_;
    QElapsedTimer replotClock_; // 本次重画起点
    QElapsedTimer statWindow_;  // 本统计窗起点
    int replotCount_ = 0;
    double replotTotalMs_ = 0.0;
    double replotMaxMs_ = 0.0;
};

// ============================================================
// GMBAngleChart — inline 实现（header-only）
// ============================================================

inline GMBAngleChart::GMBAngleChart(std::function<void(const QString &)> showMsg, QWidget *parent)
    : QCustomPlot(parent), showMsg_(std::move(showMsg))
{
    // 四条各取一色，**1.5 px 实线、抗锯齿**（2026-09-15：1 px 不抗锯齿观感太差，用户要求恢复线宽）。
    // **虚线不恢复**：QCustomPlot 画虚线要沿整条折线逐段算点划、用不上快速折线，是几种画法里最慢的；四色互异，图例足以区分。
    // 卡不卡以重画耗时统计（见类注）为准。
    const std::array<std::pair<QString, QPen>, kCurveCount> styles{{
        {QStringLiteral("云台水平"), QPen(QColor(30, 144, 255), 1.5)},
        {QStringLiteral("云台俯仰"), QPen(QColor(255, 100, 50), 1.5)},
        {QStringLiteral("世界方位"), QPen(QColor(46, 160, 67), 1.5)},
        {QStringLiteral("世界高度"), QPen(QColor(148, 103, 189), 1.5)},
    }};
    for (int i = 0; i < kCurveCount; ++i)
    {
        graphs_[i] = addGraph(xAxis, yAxis);
        graphs_[i]->setName(styles[i].first);
        graphs_[i]->setPen(styles[i].second);
    }
    setPlottingHint(QCP::phFastPolylines, true);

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
    connect(this, &QCustomPlot::beforeReplot, this, &GMBAngleChart::onBeforeReplot);
    connect(this, &QCustomPlot::afterReplot, this, &GMBAngleChart::onAfterReplot);
    statWindow_.start();
}

inline void GMBAngleChart::onBeforeReplot() { replotClock_.start(); }

// 一次重画结束：记账；统计窗满了就汇总一行交回调、重开一窗。隐藏时不重画，也就不记。
inline void GMBAngleChart::onAfterReplot()
{
    const double ms = replotClock_.nsecsElapsed() / 1.0e6;
    ++replotCount_;
    replotTotalMs_ += ms;
    replotMaxMs_ = std::max(replotMaxMs_, ms);
    if (statWindow_.elapsed() < kStatWindowMs)
        return;
    if (showMsg_)
        showMsg_(QStringLiteral("角度图重画（最近 %1 s）：%2 次，平均 %3 ms，最长 %4 ms，每线 %5 点")
                     .arg(statWindow_.elapsed() / 1000.0, 0, 'f', 0)
                     .arg(replotCount_)
                     .arg(replotTotalMs_ / replotCount_, 0, 'f', 2)
                     .arg(replotMaxMs_, 0, 'f', 2)
                     .arg(graphs_[kPan]->dataCount()));
    replotCount_ = 0;
    replotTotalMs_ = 0.0;
    replotMaxMs_ = 0.0;
    statWindow_.restart();
}

inline void GMBAngleChart::append(const double tSec, const double pan, const double tilt, const double azimuth,
                                  const double elevation)
{
    const std::array<double, kCurveCount> values{pan, tilt, azimuth, elevation};
    for (int i = 0; i < kCurveCount; ++i)
    {
        graphs_[i]->addData(tSec, values[i]);
        graphs_[i]->data()->removeBefore(tSec - kWindowSec); // 滑出窗口的旧点（容器头部删除有预留，不整体搬移）
    }
    xAxis->setRange(tSec - kWindowSec, tSec);
    // **不可见就只收数据、不重画**：两台云台各有一张图，切到别的页时它们照样每 0.5 s 重画一次，纯属白算。切回来时补画（showEvent）。
    if (isVisible())
        replot(rpQueuedReplot);
    else
        stale_ = true;
    emit appended(tSec, pan, tilt, azimuth, elevation);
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

inline void GMBAngleChart::showEvent(QShowEvent *event)
{
    QCustomPlot::showEvent(event);
    if (stale_)
    {
        stale_ = false;
        replot(rpQueuedReplot); // 隐藏期间攒下的点，切回可见时补画一次
    }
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

// ============================================================
// AngleReadoutCard — 云台的实时角度读数（状态展示分区的内容）
//
// 云台系水平 / 俯仰 + 世界系方位 / 高度。数据接本图的 appended 信号——实时信息与角度图同一条通路（每 0.5 s
// 一点、主线程），不另开信道。NaN = 世界角够不着，显示"—"。
// （2026-09-14 并进本文件：它只读本图，唯一的使用者是云台族层做的状态展示分区。）
// ============================================================
class AngleReadoutCard final : public QWidget
{
    Q_OBJECT
public:
    explicit AngleReadoutCard(const GMBAngleChart &chart, QWidget *parent = nullptr)
        : QWidget(parent), pan_(makeValue()), tilt_(makeValue()), azimuth_(makeValue()), elevation_(makeValue())
    {
        auto *grid = new QGridLayout(this);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->addWidget(new QLabel(QStringLiteral("云台水平")), 0, 0);
        grid->addWidget(new QLabel(QStringLiteral("云台俯仰")), 0, 1);
        grid->addWidget(pan_, 1, 0);
        grid->addWidget(tilt_, 1, 1);
        grid->addWidget(new QLabel(QStringLiteral("世界方位")), 2, 0);
        grid->addWidget(new QLabel(QStringLiteral("世界高度")), 2, 1);
        grid->addWidget(azimuth_, 3, 0);
        grid->addWidget(elevation_, 3, 1);

        connect(&chart, &GMBAngleChart::appended, this, &AngleReadoutCard::display);
    }

private slots:
    void display(double, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        pan_->setText(format(pan));
        tilt_->setText(format(tilt));
        azimuth_->setText(format(azimuth));
        elevation_->setText(format(elevation));
    }

private:
    [[nodiscard]] static QLabel *makeValue()
    {
        auto *label = new QLabel(QStringLiteral("—"));
        QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        mono.setPointSizeF(mono.pointSizeF() * 1.3);
        label->setFont(mono);
        return label;
    }

    [[nodiscard]] static QString format(const double v)
    {
        return std::isnan(v) ? QStringLiteral("—") : QString::number(v, 'f', 2) + QStringLiteral("°");
    }

    QLabel *pan_; // 布局接管所有权
    QLabel *tilt_;
    QLabel *azimuth_;
    QLabel *elevation_;
};
