#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <utility>
#include <QDateTime>
#include <QObject>
#include <QQuickItem>
#include <QString>

#include "Chart/Base/ChartTicks.h"
#include "Chart/Base/SeriesChart.h"

// ============================================================
// GMBAngleChart.h —— 云台角度图（横轴时间 / 纵轴角度）
//
// 四条曲线共用一组时间戳：云台系水平（pan）、俯仰（tilt），世界系方位（azimuth）、高度（elevation）。
// 四条同进同删，下标始终对齐。世界角缺席（反解够不着）传 NaN，曲线在该处断开。
//
// · 纵轴固定 0～360°；横轴是环里实际覆盖的那段时间（见 boundsX）。没有控件条。
// · 投喂：append(时刻秒, 四个角)，来一点收一点，**本图不限频**（铭辰的回显是 100 Hz，原样进来）。
//   画的那头靠 SeriesChart 每帧抽稀；存的那头是**定长环**（kMaxPoints），驻留量是常数。
// · 悬停：吸附到最近的采样点，竖线 + 读数框同时显示该时刻的四个值。
// · 摆放归 AngleView.qml；GMBAngleChart 这一层只持绘图 item。
// ============================================================

// ------------------------------------------------------------
// AngleChartItem —— 图本体（自绘 item）
// ------------------------------------------------------------
class AngleChartItem final : public SeriesChart
{
    Q_OBJECT
public:
    // window = 图看多长（显示决定，官邸定）；interval = 回显间隔（协议事实，住宪法）。环长 = 两者之商，只在这儿算一次。
    AngleChartItem(const std::chrono::milliseconds window, const std::chrono::milliseconds interval)
        : kMaxPoints(static_cast<int>(window / interval)), kWindowSec(std::chrono::duration<double>(window).count())
    {
        Q_ASSERT(kMaxPoints > 0); // 窗比回显间隔还短：宪法写错了，是编程错误
        static const std::array<std::pair<QString, QColor>, kCurveCount> kStyles{{
            {QStringLiteral("云台水平"), QColor(30, 144, 255)},
            {QStringLiteral("云台俯仰"), QColor(255, 100, 50)},
            {QStringLiteral("世界方位"), QColor(46, 160, 67)},
            {QStringLiteral("世界高度"), QColor(148, 103, 189)},
        }};
        for (const auto &[name, color] : kStyles)
            series_.append(Series{name, color, {}});

        xAxis_.title = QStringLiteral("时间");
        // 首点到来前按**设计窗**占位：从此刻追溯一个窗宽（10-09 用户定：没数据也要有像样的轴）。这是绘图里唯一
        // 读墙钟的地方，且只在没数据时——首点一到，时间只来自收集器的盖章、界由数据定（boundsX）。
        // **布局之前直写区间**：此刻还没有绘图区，走不了 reconcile 那条。
        const auto [lo, hi] = designWindow();
        xAxis_.lo = lo;
        xAxis_.hi = hi;
        yAxis_.title = QStringLiteral("角度 (°)");
        yAxis_.lo = kAngleLo;
        yAxis_.hi = kAngleHi;
        xAxis_.minSpan = kMinTimeSpan;
        yAxis_.minSpan = kMinAngleSpan;
    }

    // [主] 写入一个采样（°）。tSec = epoch 秒（横轴的视口单位）。不限频——频率由投喂方控制。
    void append(const double tSec, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        const std::array<double, kCurveCount> values{pan, tilt, azimuth, elevation};
        for (int i = 0; i < kCurveCount; ++i)
            series_[i].points.append(QPointF(tSec, values[i]));
        // **按点数裁，不按时间裁**（用户定）：定长环，满则挤掉最旧的。
        //   · 驻留量是常数，与回显速率无关；
        //   · 不拿墙钟当裁刀——tSec 源自 RxTime（system_clock），按时间裁的话墙钟向前跳一下，
        //     整扇窗的点会被一轮删光。
        // 代价：窗的时间宽度不固定（见 boundsX）。墙钟向后跳时新点的 x 小于旧点、序列不再单调，
        // 那是拿墙钟当横轴的固有代价，与裁剪方式无关（SeriesChart::thin 见到不单调会原样全画）。
        // 四条同进同删，删几个只按第一条算一次（Qt 6 的 QList 从头删是 O(1)）。
        if (const int over = static_cast<int>(series_[0].points.size()) - kMaxPoints; over > 0)
            for (int i = 0; i < kCurveCount; ++i)
                series_[i].points.remove(0, over);
        dataChanged();
    }

protected:
    // 横轴的界：**数据范围外扩到整桶**，与风羽图同一个式子。
    // 代价明码：环灌满之前（开机头两分钟）横轴会一路伸缩——用户定：不为这一段另走一套「预估窗」。
    // 本图桶长是一像素一档，外扩不超过两个桶，画在轴上看不出来。
    [[nodiscard]] std::pair<double, double> boundsX(const double lo, const double hi) const override
    {
        const QList<QPointF> &pts = series_[0].points;
        if (!(hi > lo))
            return {lo, hi}; // 没布局：界立不住，原样交回
        if (pts.isEmpty())
            return designWindow(); // 没数据：设计窗从此刻追溯，刻度照画
        return bucketedX(pts.constFirst().x(), pts.constLast().x(), hi - lo);
    }
    // 纵轴恒是 0～360°：水平 / 方位占满 0～360；俯仰与高度角只落在其中一小段，负值（铭辰俯仰可到
    // −2°）画出界、被裁掉，可接受。
    // 对照基类 `bucketed` 上方那张表，本轴是「范围恒定 + bin 恒定」那一格：范围是值域、不随实测角
    // 变；连续曲线不按桶摆图元 ⇒ bin ≡ 最小单位 ⇒ 外扩恒定 ⇒ 界恒定，交个常量就完了。
    // ⚠ 别把范围改成"随数据变"：云台停在 50° 时纵轴会缩到 50 附近。
    [[nodiscard]] std::pair<double, double> boundsY(double, double) const override
    {
        return {kAngleLo, kAngleHi};
    }
    [[nodiscard]] double fullSpanX() const override
    {
        const QList<QPointF> &pts = series_[0].points;
        return pts.isEmpty() ? kWindowSec : bucketedFullSpanX(pts.constFirst().x(), pts.constLast().x());
    }
    [[nodiscard]] double fullSpanY() const override { return kAngleHi - kAngleLo; }

    // 刻度：两根轴的视口单位就是要显示的量——横轴 epoch 秒走钟表阶梯，纵轴度走十进制阶梯。
    [[nodiscard]] QList<AxisText> ticksX(const double lo, const double hi, const int target) const override
    {
        return ChartTicks::clock(lo, hi, target);
    }
    [[nodiscard]] QList<AxisText> ticksY(const double lo, const double hi, const int target) const override
    {
        return ChartTicks::decimal(lo, hi, target);
    }

    // 吸附到最近的采样点，给出该时刻的四个值
    [[nodiscard]] std::optional<AxisText> hoverProbe(const double dataX) const override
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
        return AxisText{key, text};
    }

private:
    // 没数据时的占位区间：从此刻追溯一个窗宽（epoch 秒，与数据同单位）。
    [[nodiscard]] std::pair<double, double> designWindow() const
    {
        const double now = QDateTime::currentMSecsSinceEpoch() / 1000.0;
        return {now - kWindowSec, now};
    }

    static constexpr int kCurveCount = 4;
    // 环长（每条曲线驻留的点数上限）——**本图唯一的不变量**：窗 ÷ 回显间隔，构造时算一次。两台云台的回显
    // 间隔差 50 倍（铭辰 10 ms → 12000 点，视强 500 ms → 240 点），一个数服不了两边；两个因子都由官邸交来。
    const int kMaxPoints;
    const double kWindowSec; // 窗宽（秒）：没数据时占位窗的跨度兼缩放上限；有数据后界只看数据

    static constexpr double kAngleLo = 0.0;
    static constexpr double kAngleHi = 360.0;
    // 缩放下限：纵向 1° 已远细于云台角度精度（协议分辨率 0.01°，但读数抖动远大于此），再放大只是放大噪声。
    static constexpr double kMinAngleSpan = 1.0;
    static constexpr double kMinTimeSpan = 5.0;
};

// ------------------------------------------------------------
// GMBAngleChart —— 对外这一层：只持绘图 item，摆放归 AngleView.qml
//（C++ 持"值与零件"，QML 管"怎么摆"）。
// ------------------------------------------------------------
class GMBAngleChart final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item CONSTANT) // 绘图区：QML 那份把它挂进自己的场景
public:
    // 窗宽与回显间隔都由官邸交来（窗是显示决定、间隔是协议事实），环长在图里算（见 AngleChartItem）。
    GMBAngleChart(const std::chrono::milliseconds window, const std::chrono::milliseconds interval,
                  QObject *parent = nullptr)
        : QObject(parent), item_(new AngleChartItem(window, interval))
    {
    }

    ~GMBAngleChart() override { delete item_; } // item 无 parent，本类独持

    [[nodiscard]] QQuickItem *item() const { return item_; }

    // [主] 写入一个采样（°）。
    void append(const double tSec, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        item_->append(tSec, pan, tilt, azimuth, elevation);
        Q_EMIT appended(tSec, pan, tilt, azimuth, elevation);
    }

Q_SIGNALS:
    // [主] 一个采样已写入（参数同 append）。设备页的实时角度读数接它——实时信息与角度图同一条通路。
    void appended(double tSec, double pan, double tilt, double azimuth, double elevation);

private:
    AngleChartItem *item_; // 本类独持（无 parent）；QML 挂它只是换 parent，摘还见 Workbench 的析构
};
