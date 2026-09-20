#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <utility>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFont>
#include <QFontDatabase>
#include <QGridLayout>
#include <QLabel>
#include <QString>
#include <QWidget>

#include "QuickChartHost.h"
#include "QuickChartItem.h"

// ============================================================
// GMBAngleChart — 云台角度时间窗滑动图（X=时间 / Y=角度）
//
// 四条曲线共用一组时间戳：云台系水平(pan)、俯仰(tilt)，世界系方位(azimuth)、高度(elevation)。
// 纵轴固定 0～360°，横轴固定最近 10 分钟、跟最新一点滑动；无控件条。
//
// 投喂：append(时刻秒, 四个角)，来一点收一点。**抽稀由投喂方在跨线程投递之前做**
//   （GMBDevice 常态灶每 0.5 s 至多投一次）。世界角缺席（反解够不着）传 NaN，曲线在该处断开。
//   四条曲线同进同删，下标始终对齐。
// 悬停：吸附到最近的采样点，竖线 + 读数框同时显示该时刻的四个值。
//
// **2026-09-20 从 QCustomPlot 换成 Qt Quick 场景图自绘**（见记忆 project-qml-migration）：
//   · 对外 API 一字未改（ctor / append / appended），故 `GMBDevice` 与 `AngleReadoutCard` 都不用动；
//   · `GMBAngleChart` 现在 IS-A `QuickChartHost`（仍是 QWidget），`charts()` 交 QWidget* 那条口照旧；
//   · 曲线 / 网格 / 边框 / 悬停线全在 QSGGeometryNode 里走 GPU，文字在 QQuickPaintedItem 图层；
//   · **不可见不重画**不用自己写了——控件隐藏时 Qt 根本不来画（从前要 stale_ + showEvent 补画）；
//   · **虚线的禁令随 QCP 一起作废**（那是 QCP 画虚线慢），但四色 + 图例已经够分，暂不恢复虚线。
//   · 耗时统计保留，口径从"一次 replot"换成"一次几何重建"，仍每 10 s 汇总一行进设备日志。
// ============================================================

// ------------------------------------------------------------
// AngleChartItem —— 图本体（自绘 item）
// ------------------------------------------------------------
class AngleChartItem final : public QuickChartItem
{
    Q_OBJECT
public:
    explicit AngleChartItem(std::function<void(const QString &)> showMsg)
        : showMsg_(std::move(showMsg))
    {
        static const std::array<std::pair<QString, QColor>, kCurveCount> kStyles{{
            {QStringLiteral("云台水平"), QColor(30, 144, 255)},
            {QStringLiteral("云台俯仰"), QColor(255, 100, 50)},
            {QStringLiteral("世界方位"), QColor(46, 160, 67)},
            {QStringLiteral("世界高度"), QColor(148, 103, 189)},
        }};
        for (const auto &[name, color] : kStyles)
            series_.append(Series{name, color, {}});

        const double now = QDateTime::currentMSecsSinceEpoch() / 1000.0;
        xAxis_.timeAxis = true;
        xAxis_.title = QStringLiteral("时间");
        xAxis_.lo = now - kWindowSec; // 首点到来前也显示一个完整的窗
        xAxis_.hi = now;
        yAxis_.title = QStringLiteral("角度 (°)");
        yAxis_.lo = kAngleLo;
        yAxis_.hi = kAngleHi;
        statWindow_.start();
    }

    // [主] 写入一个采样（°）。tSec = 秒（DateTime 轴口径）。不限频——频率由投喂方控制。
    void append(const double tSec, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        const std::array<double, kCurveCount> values{pan, tilt, azimuth, elevation};
        for (int i = 0; i < kCurveCount; ++i)
            series_[i].points.append(QPointF(tSec, values[i]));
        // 滑出窗口的旧点：四条同进同删，删几个只按第一条算一次（Qt 6 的 QList 从头删是 O(1)）
        const double cut = tSec - kWindowSec;
        int drop = 0;
        while (drop < series_[0].points.size() && series_[0].points[drop].x() < cut)
            ++drop;
        if (drop > 0)
            for (int i = 0; i < kCurveCount; ++i)
                series_[i].points.remove(0, drop);
        xAxis_.lo = cut;
        xAxis_.hi = tSec;
        refresh();
    }

protected:
    // 吸附到最近的采样点，给出该时刻的四个值
    [[nodiscard]] std::optional<HoverInfo> hoverProbe(const double dataX) const override
    {
        const QList<QPointF> &keys = series_[0].points;
        if (keys.isEmpty())
            return std::nullopt;
        auto it = std::lower_bound(keys.cbegin(), keys.cend(), dataX,
                                   [](const QPointF &p, const double v) { return p.x() < v; });
        if (it == keys.cend())
            --it;
        else if (it != keys.cbegin() && dataX - (it - 1)->x() < it->x() - dataX)
            --it;
        const int index = static_cast<int>(it - keys.cbegin());
        const double key = it->x();

        QString text = QDateTime::fromMSecsSinceEpoch(qRound64(key * 1000.0)).toString(QStringLiteral("HH:mm:ss.zzz"));
        for (const auto &s : series_)
        {
            const double v = s.points[index].y(); // 四条同进同删，下标对齐
            text += QStringLiteral("\n%1  %2").arg(
                s.name, std::isnan(v) ? QStringLiteral("—") : QString::number(v, 'f', 2) + QStringLiteral("°"));
        }
        return HoverInfo{key, text};
    }

    // 几何重建耗时统计：每 kStatWindowMs 汇总一行交回调（本层对设备日志零认知）。
    // QQuickWidget 在 GUI 线程渲染，故这里就是主线程；隐藏时不来画，也就不记。
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override
    {
        QElapsedTimer clock;
        clock.start();
        QSGNode *node = QuickChartItem::updatePaintNode(oldNode, data);
        const double ms = clock.nsecsElapsed() / 1.0e6;
        ++frameCount_;
        frameTotalMs_ += ms;
        frameMaxMs_ = std::max(frameMaxMs_, ms);
        if (statWindow_.elapsed() >= kStatWindowMs)
        {
            if (showMsg_)
                showMsg_(QStringLiteral("角度图重建（最近 %1 s）：%2 次，平均 %3 ms，最长 %4 ms，每线 %5 点")
                             .arg(statWindow_.elapsed() / 1000.0, 0, 'f', 0)
                             .arg(frameCount_)
                             .arg(frameTotalMs_ / frameCount_, 0, 'f', 3)
                             .arg(frameMaxMs_, 0, 'f', 3)
                             .arg(series_[0].points.size()));
            frameCount_ = 0;
            frameTotalMs_ = 0.0;
            frameMaxMs_ = 0.0;
            statWindow_.restart();
        }
        return node;
    }

private:
    static constexpr int kCurveCount = 4;
    static constexpr double kWindowSec = 600.0; // 时间窗 10 分钟
    static constexpr double kAngleLo = 0.0;
    static constexpr double kAngleHi = 360.0;
    static constexpr qint64 kStatWindowMs = 10000;

    const std::function<void(const QString &)> showMsg_;
    QElapsedTimer statWindow_;
    int frameCount_ = 0;
    double frameTotalMs_ = 0.0;
    double frameMaxMs_ = 0.0;
};

// ------------------------------------------------------------
// GMBAngleChart —— 对外这一层（宿主 QWidget），API 与从前的 QCP 版一致
// ------------------------------------------------------------
class GMBAngleChart final : public QuickChartHost
{
    Q_OBJECT
public:
    // showMsg = 消息回调（几何重建耗时统计写这里；空 = 不记）。
    explicit GMBAngleChart(std::function<void(const QString &)> showMsg, QWidget *parent = nullptr)
        : QuickChartHost(new AngleChartItem(std::move(showMsg)), parent)
    {
    }

    // [主] 写入一个采样（°）。
    void append(const double tSec, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        static_cast<AngleChartItem *>(item())->append(tSec, pan, tilt, azimuth, elevation);
        emit appended(tSec, pan, tilt, azimuth, elevation);
    }

signals:
    // [主] 一个采样已写入（参数同 append）。设备页的实时角度读数接它——实时信息与角度图同一条通路。
    void appended(double tSec, double pan, double tilt, double azimuth, double elevation);
};

// ============================================================
// AngleReadoutCard — 云台的实时角度读数（状态展示分区的内容）
//
// 云台系水平 / 俯仰 + 世界系方位 / 高度。数据接本图的 appended 信号——实时信息与角度图同一条通路（每 0.5 s
// 一点、主线程），不另开信道。NaN = 世界角够不着，显示"—"。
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
