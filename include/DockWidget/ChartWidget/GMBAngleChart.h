#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <utility>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QQuickItem>
#include <QString>

#include "SeriesChart.h"

// ============================================================
// GMBAngleChart — 云台角度时间窗滑动图（X=时间 / Y=角度）
//
// 四条曲线共用一组时间戳：云台系水平(pan)、俯仰(tilt)，世界系方位(azimuth)、高度(elevation)。
// 纵轴固定 0～360°，横轴固定最近 2 分钟、跟最新一点滑动；无控件条。
//
// 投喂：append(时刻秒, 四个角)，来一点收一点，**本图不限频**。
//   ⚠ 2026-09-25 起投喂方也不限频了（GMBDevice 常态灶的 0.5 s 节拍随判到位判据换模型一并删除），
//   于是 MCZT 的 100~200 Hz 回显原样灌进来。两手应对，都已落地：
//     · 画的那头 —— SeriesChart::thinned 每帧按像素列抽稀（原始点列不动，放大回去全在）；
//     · 存的那头 —— 窗从 10 分钟收到 2 分钟（kWindowSec，用户 2026-09-25：实测也觉得 10 分钟稍长），
//       驻留点数随之降到五分之一（200 Hz × 120 s × 4 条 ≈ 9.6 万点）。
//   世界角缺席（反解够不着）传 NaN，曲线在该处断开。
//   四条曲线同进同删，下标始终对齐。
// 悬停：吸附到最近的采样点，竖线 + 读数框同时显示该时刻的四个值。
//
// **2026-09-20 从 QCustomPlot 换成 Qt Quick 场景图自绘**（见记忆 project-qml-migration）：
//   · 对外 API 一字未改（ctor / append / appended），故 `GMBDevice` 不用动；
//   · 2026-09-21 起 `GMBAngleChart` 不再是控件，只持绘图 item（摆放归 qml/AngleChartView.qml）；
//   · 曲线 / 网格 / 边框 / 悬停线全在 QSGGeometryNode 里走 GPU，文字在 QQuickPaintedItem 图层；
//   · **不可见不重画**不用自己写了——控件隐藏时 Qt 根本不来画（从前要 stale_ + showEvent 补画）；
//   · **虚线的禁令随 QCP 一起作废**（那是 QCP 画虚线慢），但四色 + 图例已经够分，暂不恢复虚线。
//   · 耗时统计保留，口径从"一次 replot"换成"一次几何重建"，仍每 10 s 汇总一行进设备日志。
// ============================================================

// ------------------------------------------------------------
// AngleChartItem —— 图本体（自绘 item）
// ------------------------------------------------------------
class AngleChartItem final : public SeriesChart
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
        // 首点到来前也显示一个完整的窗。**布局之前直写区间**：此刻还没有用户、也没有绘图区，
        // 走不了 reconcile 那条（plotRect 是空的）；布局一到 geometryChange 就会去问界。
        xAxis_.lo = now - kWindowSec;
        xAxis_.hi = now;
        yAxis_.title = QStringLiteral("角度 (°)");
        yAxis_.lo = kAngleLo;
        yAxis_.hi = kAngleHi;
        xAxis_.minSpan = kMinTimeSpan;
        yAxis_.minSpan = kMinAngleSpan;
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
        dataChanged();
    }

protected:
    // 界 = **最后一点往回推一个窗**（不是"最早那点到最晚那点"）：窗没灌满时也该显示整扇窗，
    // 否则头几秒里横轴会随着点数增长不停伸缩。**本图的界与视口、像素都无关**——折线图元只有
    // 1.5 px 宽，没有风羽图那种"图元画在桶心、桶心可能越过最后一个时间戳"的问题。
    [[nodiscard]] std::pair<double, double> boundsX(double, double, double) const override
    {
        const QList<QPointF> &pts = series_[0].points;
        const double now = pts.isEmpty() ? QDateTime::currentMSecsSinceEpoch() / 1000.0 : pts.constLast().x();
        return {now - kWindowSec, now};
    }
    // 纵轴恒是 0~360°（见类注：pan-tilt 模型下高度角不会出 0~90，协议俯仰那 2° 画出界可接受）。
    [[nodiscard]] std::pair<double, double> boundsY(double, double, double) const override
    {
        return {kAngleLo, kAngleHi};
    }
    // 本图的界与视口、像素都无关 ⇒ 「满视口下的界宽」就是界宽本身，两个问题合成一个答案。
    [[nodiscard]] double fullSpanX(double) const override { return kWindowSec; }
    [[nodiscard]] double fullSpanY(double) const override { return kAngleHi - kAngleLo; }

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
    // 时间窗 2 分钟（2026-09-25 由 10 分钟收窄）。两个理由同时成立：用户实测觉得 10 分钟太长，
    // 看不清眼前这一段；以及 200 Hz 回显下驻留点数直接按比例降到五分之一。
    static constexpr double kWindowSec = 120.0;
    static constexpr double kAngleLo = 0.0;
    static constexpr double kAngleHi = 360.0;
    // 缩放下限：纵向 1° 已远细于云台角度精度（协议分辨率 0.01°，但读数抖动远大于此），再放大只是放大噪声。
    static constexpr double kMinAngleSpan = 1.0;
    static constexpr double kMinTimeSpan = 5.0;
    static constexpr qint64 kStatWindowMs = 10000;

    const std::function<void(const QString &)> showMsg_;
    QElapsedTimer statWindow_;
    int frameCount_ = 0;
    double frameTotalMs_ = 0.0;
    double frameMaxMs_ = 0.0;
};

// ------------------------------------------------------------
// GMBAngleChart —— 对外这一层。**不再是控件**（2026-09-21）：只持绘图 item，
// 摆放归 qml/AngleChartView.qml（本图没有控件条，那份 QML 就只有一块画布）。
// 形制与 PcapNetworkCard 那次一样：C++ 持"值与零件"，QML 管"怎么摆"。
// 对外 API（ctor 实参、append、appended）与从前的 QCP 版一字不差。
// ------------------------------------------------------------
class GMBAngleChart final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item CONSTANT) // 绘图区：QML 那份把它挂进自己的场景
public:
    // showMsg = 消息回调（几何重建耗时统计写这里；空 = 不记）。
    explicit GMBAngleChart(std::function<void(const QString &)> showMsg, QObject *parent = nullptr)
        : QObject(parent), item_(new AngleChartItem(std::move(showMsg)))
    {
    }

    ~GMBAngleChart() override { delete item_; } // item 无 parent，本类独持

    [[nodiscard]] QQuickItem *item() const { return item_; }

    // [主] 写入一个采样（°）。
    void append(const double tSec, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        item_->append(tSec, pan, tilt, azimuth, elevation);
        emit appended(tSec, pan, tilt, azimuth, elevation);
    }

signals:
    // [主] 一个采样已写入（参数同 append）。设备页的实时角度读数接它——实时信息与角度图同一条通路。
    void appended(double tSec, double pan, double tilt, double azimuth, double elevation);

private:
    AngleChartItem *item_; // 本类独持（无 parent）；QML 挂它只是换 parent，摘还见 Workbench 的析构
};
