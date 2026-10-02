#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <utility>
#include <QDateTime>
#include <QObject>
#include <QQuickItem>
#include <QString>

#include "ChartTicks.h"
#include "SeriesChart.h"

// ============================================================
// GMBAngleChart — 云台角度时间窗滑动图（X=时间 / Y=角度）
//
// 四条曲线共用一组时间戳：云台系水平(pan)、俯仰(tilt)，世界系方位(azimuth)、高度(elevation)。
// 纵轴固定 0～360°；横轴跟最新一点滑动，**窗宽 = 环实际覆盖的那段时间**（见 boundsX）；无控件条。
//
// 投喂：append(时刻秒, 四个角)，来一点收一点，**本图不限频**。
//   ⚠ 2026-09-25 起投喂方也不限频了（GMBDevice 常态灶的 0.5 s 节拍随判到位判据换模型一并删除），
//   于是 MCZT 的 100~200 Hz 回显原样灌进来。两手应对，都已落地：
//     · 画的那头 —— SeriesChart::thinned 每帧按像素列抽稀（原始点列不动，放大回去全在）；
//     · 存的那头 —— 窗从 10 分钟收到 2 分钟（用户 2026-09-25：实测也觉得 10 分钟稍长）；
//       **2026-10-01 又把"裁时间"改成"裁点数"**（kMaxPoints，定长环）：驻留量从此是常数、
//       与回显速率无关，代价是窗的时间宽度不再固定。两处理由见 append 与 boundsX。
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
//   · 耗时统计曾随迁（口径换成"一次几何重建"，每 10 s 一行），**2026-10-01 删除**——
//     它是绘制热路径上的 Debug 件，测完就该走（用户裁定）；要量再临时加回来。
// ============================================================

// ------------------------------------------------------------
// AngleChartItem —— 图本体（自绘 item）
// ------------------------------------------------------------
class AngleChartItem final : public SeriesChart
{
    Q_OBJECT
public:
    explicit AngleChartItem(const int maxPoints) : kMaxPoints(maxPoints)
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
        xAxis_.title = QStringLiteral("时间");
        // 首点到来前也显示一个完整的窗。**布局之前直写区间**：此刻还没有用户、也没有绘图区，
        // 走不了 reconcile 那条（plotRect 是空的）；布局一到 geometryChange 就会去问界。
        xAxis_.lo = now - kNominalSpanSec;
        xAxis_.hi = now;
        yAxis_.title = QStringLiteral("角度 (°)");
        yAxis_.lo = kAngleLo;
        yAxis_.hi = kAngleHi;
        xAxis_.minSpan = kMinTimeSpan;
        yAxis_.minSpan = kMinAngleSpan;
    }

    // [主] 写入一个采样（°）。tSec = 秒（DateTime 轴口径）。不限频——频率由投喂方控制。
    void append(const double tSec, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        const std::array<double, kCurveCount> values{pan, tilt, azimuth, elevation};
        for (int i = 0; i < kCurveCount; ++i)
            series_[i].points.append(QPointF(tSec, values[i]));
        // ⚙**按点数裁，不按时间裁**（2026-10-01 用户）：定长环，满则挤掉最旧的。
        // 从前是 `cut = tSec - kWindowSec` 按时间裁，两个毛病：
        //   · **驻留量随回显速率浮动**——同样 2 分钟，100 Hz 存 1.2 万点/线，200 Hz 就是 2.4 万；
        //   · **拿墙钟当裁刀**：tSec 源自 RxTime（system_clock）。墙钟向前跳一下，cut 跟着跳，
        //     一轮把整扇窗的点全删光；向后跳则新点的 x 小于旧点，**序列不再单调**，而下游的
        //     分桶与求界都是按升序写的。
        // 换成定长环之后，驻留量是常数、"整窗被抹掉"这条结构性消失（非单调仍在，那是拿墙钟
        // 当横轴的固有代价，与裁剪方式无关）。代价：**窗的时间宽度不再固定**，见 boundsX。
        // 四条同进同删，删几个只按第一条算一次（Qt 6 的 QList 从头删是 O(1)）。
        if (const int over = static_cast<int>(series_[0].points.size()) - kMaxPoints; over > 0)
            for (int i = 0; i < kCurveCount; ++i)
                series_[i].points.remove(0, over);
        dataChanged();
    }

protected:
    // ── 界：**数据范围外扩到整桶**，与风羽图同一个式子（2026-10-01 用户定：统一逻辑）────
    // 从前这儿另走一套「最后一点往回推一个预估窗」，理由是"窗没灌满时也该显示整扇窗，否则
    // 头几秒横轴会不停伸缩"。**那条已放弃**（用户同日拍板）：两家本是同一件事——环灌满之后
    // `{last − 跨度, last}` 恒等于 `{first, last}`，差的只是外扩那一点点，而本图桶长是一像素
    // 一档（≈0.12 s），外扩 ≤2 桶 ≈0.25 s，画在两分钟的轴上看不出来。
    // **代价明码**：开机头两分钟（环灌满之前）横轴会一路伸缩。换来的是两个子类一行对一行。
    [[nodiscard]] std::pair<double, double> boundsX(const double lo, const double hi) const override
    {
        const QList<QPointF> &pts = series_[0].points;
        if (pts.isEmpty() || !(hi > lo))
            return {lo, hi}; // 没数据 / 没布局：界立不住，原样交回（ctor 已摆好出生时那扇窗）
        return bucketedX(pts.constFirst().x(), pts.constLast().x(), hi - lo);
    }
    // 纵轴恒是 0~360°（见类注：pan-tilt 模型下高度角不会出 0~90，协议俯仰那 2° 画出界可接受）。
    // 对照基类 `bucketed` 上方那张表：**本轴是"范围恒定 + bin 恒定"那一格**——
    // 范围是协议值域（0~360°，不随实测角变），而本轴**不抽稀**（连续曲线，没有"图元占一个桶"
    // 这回事）⇒ bin ≡ 最小单位 ⇒ 外扩恒定 ⇒ 界恒定。两样都不动，所以这一口交个常量就完了，
    // 真走一趟 `bucketed` 只会白添一个最小单位。
    //
    // 风羽图的纵轴是隔壁那一格：**范围同样恒定**（0..H−1 门），动的是 bin（gpb 随跨度变），
    // 于是外扩变、界跟着变。两者的差别在 bin，不在"报什么"。
    //
    // ⚠ 别把范围改成"随数据变"：那是把这一格挪到第一格去，云台停在 50° 时纵轴会缩到 50 附近。
    [[nodiscard]] std::pair<double, double> boundsY(double, double) const override
    {
        return {kAngleLo, kAngleHi};
    }
    [[nodiscard]] double fullSpanX() const override
    {
        const QList<QPointF> &pts = series_[0].points;
        return pts.isEmpty() ? 0.0 : bucketedFullSpanX(pts.constFirst().x(), pts.constLast().x());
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
    static constexpr int kCurveCount = 4;
    // 时间窗 2 分钟（2026-09-25 由 10 分钟收窄）。两个理由同时成立：用户实测觉得 10 分钟太长，
    // 看不清眼前这一段；以及 200 Hz 回显下驻留点数直接按比例降到五分之一。
    // 环长：**官邸按"本窗 ÷ 自己的回显间隔"算好递进来**，不能写成本类的常量——两台云台的
    // 回显间隔差 50 倍（铭辰 10 ms → 12000 点，视强 500 ms → 240 点），一个数服不了两边。
    // 值仍是编译期定死的，只是定在官邸那一侧（*Config::angleChartPoints）。
    const int kMaxPoints; // 驻留点数上限（每条曲线）——**本图唯一的不变量**

    static constexpr double kAngleLo = 0.0;
    static constexpr double kAngleHi = 360.0;
    // 缩放下限：纵向 1° 已远细于云台角度精度（协议分辨率 0.01°，但读数抖动远大于此），再放大只是放大噪声。
    static constexpr double kMinAngleSpan = 1.0;
    static constexpr double kMinTimeSpan = 5.0;
    // 预估窗（秒）：**只剩两个用处**——出生时摆一扇空窗（首点到来前有东西看），
    // 以及两处 *Config::angleChartPoints 按"本窗 ÷ 回显间隔"算环长（⚠ 改这个数要同步改那边）。
    // 界不再用它（2026-10-01 统一到 bucketedX）。2026-09-25 由 10 分钟收窄。
    static constexpr double kNominalSpanSec = 120.0;

};

// ------------------------------------------------------------
// GMBAngleChart —— 对外这一层。**不再是控件**（2026-09-21）：只持绘图 item，
// 摆放归 qml/AngleChartView.qml（本图没有控件条，那份 QML 就只有一块画布）。
// 形制与 PcapNetworkCard 那次一样：C++ 持"值与零件"，QML 管"怎么摆"。
// 对外 API（append / appended）与从前的 QCP 版一字不差；ctor 的消息回调随耗时统计一并去掉。
// ------------------------------------------------------------
class GMBAngleChart final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item CONSTANT) // 绘图区：QML 那份把它挂进自己的场景
public:
    // maxPoints = 环长，官邸按"本图的窗 ÷ 自己的回显间隔"算好递进来（见 AngleChartItem）。
    explicit GMBAngleChart(const int maxPoints, QObject *parent = nullptr)
        : QObject(parent), item_(new AngleChartItem(maxPoints))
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
