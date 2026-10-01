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

#include "SeriesChart.h"

// ============================================================
// GMBAngleChart — 云台角度时间窗滑动图（X=时间 / Y=角度）
//
// 四条曲线共用一组时间戳：云台系水平(pan)、俯仰(tilt)，世界系方位(azimuth)、高度(elevation)。
// 纵轴固定 0～360°；横轴跟最新一点滑动，窗宽**按驻留点数定**（见 boundsX）；无控件条。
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
        xAxis_.timeAxis = true;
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
    // ── 界：**环没灌满按预估窗，灌满之后按环实际覆盖的那段时间** ────────────────────
    // 两段各有各的理由，合起来恰好让"环长"成为唯一的不变量：
    //   · **没灌满就取 [最后一点 − 预估窗, 最后一点]**——否则头两分钟里横轴会随着点数增长
    //     不停伸缩（这条是 2026-09-25 就定下的，换成定长环不改它）；
    //   · **灌满之后取 [最早一点, 最后一点]**——环长固定，这段时间就是环真正装着的东西，
    //     再按预估窗去截就会与实际存的对不上：回显比预估快则左半边空着，慢则存了却看不见。
    // **可见的代价**：回显速率偏离预估时，窗的时间宽度跟着变（100 Hz 恰好 2 分钟，200 Hz 约
    // 1 分钟）。用户 2026-10-01 接受——"行为上奇怪，但反倒不会有 BUG"。
    //
    // **本图的界与视口、像素都无关**——折线图元只有 1.5 px 宽，没有风羽图那种"图元画在桶心、
    // 桶心可能越过最后一个时间戳"的问题。
    [[nodiscard]] std::pair<double, double> boundsX(const double lo, const double hi) const override
    {
        const QList<QPointF> &pts = series_[0].points;
        if (pts.isEmpty())
            return {lo, hi}; // 没数据：界立不住，原样交回（ctor 已摆好出生时的那扇窗）
        const double last = pts.constLast().x();
        const double span = spanSec();
        return {last - span, last};
    }
    // 纵轴恒是 0~360°（见类注：pan-tilt 模型下高度角不会出 0~90，协议俯仰那 2° 画出界可接受）。
    [[nodiscard]] std::pair<double, double> boundsY(double, double) const override
    {
        return {kAngleLo, kAngleHi};
    }
    // 本图的界与视口、像素都无关 ⇒ 「满视口下的界宽」就是界宽本身，两个问题合成一个答案。
    [[nodiscard]] double fullSpanX() const override { return spanSec(); }
    [[nodiscard]] double fullSpanY() const override { return kAngleHi - kAngleLo; }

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


private:
    static constexpr int kCurveCount = 4;
    // 时间窗 2 分钟（2026-09-25 由 10 分钟收窄）。两个理由同时成立：用户实测觉得 10 分钟太长，
    // 看不清眼前这一段；以及 200 Hz 回显下驻留点数直接按比例降到五分之一。
    // 环长：**官邸按"本窗 ÷ 自己的回显间隔"算好递进来**，不能写成本类的常量——两台云台的
    // 回显间隔差 50 倍（铭辰 10 ms → 12000 点，视强 500 ms → 240 点），一个数服不了两边。
    // 值仍是编译期定死的，只是定在官邸那一侧（*Config::angleChartPoints）。
    const int kMaxPoints; // 驻留点数上限（每条曲线）——**本图唯一的不变量**

    // 当前窗宽（秒）：没灌满用预估值，灌满后用环实际覆盖的那段。理由见 boundsX。
    [[nodiscard]] double spanSec() const
    {
        const QList<QPointF> &pts = series_[0].points;
        if (pts.size() < kMaxPoints)
            return kNominalSpanSec;
        const double d = pts.constLast().x() - pts.constFirst().x();
        return d > 0.0 ? d : kNominalSpanSec; // 时刻退化（墙钟跳过）时退回预估值，免得轴塌掉
    }
    static constexpr double kAngleLo = 0.0;
    static constexpr double kAngleHi = 360.0;
    // 缩放下限：纵向 1° 已远细于云台角度精度（协议分辨率 0.01°，但读数抖动远大于此），再放大只是放大噪声。
    static constexpr double kMinAngleSpan = 1.0;
    static constexpr double kMinTimeSpan = 5.0;
    // 预估窗（秒）：**本图自己的显示选择**（看多久），不随型号变；环没灌满时按它显示。
    // 2026-09-25 由 10 分钟收窄（用户实测觉得看不清眼前这一段）。
    // ⚠ 改这个数要同步改两处 *Config::angleChartPoints —— 那边是"本窗 ÷ 回显间隔"。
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
