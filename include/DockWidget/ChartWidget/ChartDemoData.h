#pragma once
#include <cmath>
#include <QDateTime>
#include <QRandomGenerator>
#include <QVector>

#include "GMBAngleChart.h"
#include "Wind2DChart.h"
#include "WindBarbChart.h"

// ============================================================
// ChartDemoData.h —— **测试脚手架：给三类 2D 图灌假数据**
//
// ⚠ **这是临时物，验完就删**（2026-09-25 加）。理由写清楚，免得将来有人当成功能：
//   缩放 / 拖动 / 分桶对齐 / 「数据更新不推视口」这一整套，三天里改了五轮，**一次都没在
//   有数据的情况下跑过**——手上只有云台能连，采集卡不在。没有数据的图是空白，
//   空白上试不出任何东西。
//
// 两个入口：
//   fillBarb / fill2D / fillAngle —— 灌满一整屏，给拖动 / 缩放用
//   pushBarb / pushAngle          —— 追加"最新一拍"，试**数据更新会不会把视口推走**
//
// **删除办法**：删本文件 + Workbench 里那两个 Q_INVOKABLE + Workbench.qml 里那两个按钮，
// 再从 CMakeLists 的头清单里摘掉。全仓 grep "DemoData" 能一次找齐。
//
// 数据形状刻意做得**不规则**，因为规则数据试不出真问题：
//   · 风羽图的列间隔随机抖动（1~4 分钟），**还故意留一段 3 小时的空洞**
//     —— 横轴不等距与空桶正是分桶那套要对付的东西；
//   · 角度图按 0.5 s 采样，世界角**偶尔给 NaN**（反解够不着），试曲线断开；
//   · 风速 / CNR 给一条随高度衰减的廓线加噪声。
// ============================================================

namespace ChartDemo
{

inline double rnd(const double lo, const double hi)
{
    return lo + QRandomGenerator::global()->generateDouble() * (hi - lo);
}

// ── 风羽图：灌一整天的列，列间隔随机、中间留一段空洞 ──
// 各口都收 QObject*（设备交出来的就是这个）并自己 qobject_cast——
// 这样 Workbench 不必为脚手架添类型化的访问器，删的时候也少动一处。
inline void fillBarb(QObject *obj, const int heightBins, const double gateM)
{
    auto *chartPtr = qobject_cast<WindBarbChart *>(obj);
    if (!chartPtr)
        return;
    WindBarbChart &chart = *chartPtr;
    const QDateTime now = QDateTime::currentDateTime();
    QVector<double> height(heightBins), speed(heightBins), dir(heightBins);
    for (int h = 0; h < heightBins; ++h)
        height[h] = (h + 1) * gateM;

    // 从 24 小时前往前推，列间隔 1~4 分钟随机抖动
    double back = 24 * 3600.0;
    const double holeFrom = 9 * 3600.0; // 留一段 3 小时空洞：专门试空桶与拖动越洞
    const double holeTo = 6 * 3600.0;
    while (back > 0.0)
    {
        if (!(back <= holeFrom && back >= holeTo))
        {
            const double base = rnd(2.0, 18.0);
            const double turn = rnd(0.0, 360.0);
            for (int h = 0; h < heightBins; ++h)
            {
                // 风速随高度略增 + 噪声。**失效点必须随机、且偏远端**：
                // 原来写的是 `h % 7 == 3`（每 7 个门一个 NaN），周期性的空值撞上纵向那个
                // 2 的幂的桶长就会**共振**——选中的门恒满足 8k ≡ 3 (mod 7)，于是 1500 / 4860 /
                // 8220 / 11580 / 14940 m 这些高度上整行空白，看着像渲染 bug（2026-09-25 实机撞到）。
                // 真实的失效是远端 CNR 低导致的随机丢点，所以照这个来：概率随高度线性升到 20%。
                const double lossP = 0.02 + 0.18 * (static_cast<double>(h) / heightBins);
                const bool lost = QRandomGenerator::global()->generateDouble() < lossP;
                speed[h] = lost ? std::nan("") : std::clamp(base + h * 0.02 + rnd(-1.5, 1.5), 0.0, 26.0);
                dir[h] = std::fmod(turn + h * 0.6 + rnd(-8.0, 8.0) + 360.0, 360.0);
            }
            chart.appendColumn(now.addSecs(static_cast<qint64>(-back)), height, speed, dir);
        }
        back -= rnd(60.0, 240.0);
    }
}

// 追加"最新一拍"：试数据更新时用户的视口会不会被推走
inline void pushBarb(QObject *obj, const int heightBins, const double gateM)
{
    auto *chartPtr = qobject_cast<WindBarbChart *>(obj);
    if (!chartPtr)
        return;
    WindBarbChart &chart = *chartPtr;
    QVector<double> height(heightBins), speed(heightBins), dir(heightBins);
    const double base = rnd(2.0, 18.0);
    const double turn = rnd(0.0, 360.0);
    for (int h = 0; h < heightBins; ++h)
    {
        height[h] = (h + 1) * gateM;
        speed[h] = std::clamp(base + h * 0.02 + rnd(-1.5, 1.5), 0.0, 26.0);
        dir[h] = std::fmod(turn + h * 0.6 + rnd(-8.0, 8.0) + 360.0, 360.0);
    }
    chart.appendColumn(QDateTime::currentDateTime(), height, speed, dir);
}

// ── 风速 / CNR 剖面：一条随高度衰减的廓线 + 噪声 ──
inline void fill2D(QObject *obj, const int rowCount)
{
    auto *chartPtr = qobject_cast<Wind2DChart *>(obj);
    if (!chartPtr)
        return;
    Wind2DChart &chart = *chartPtr;
    QVector<double> ws(rowCount), cnr(rowCount);
    const double peak = rnd(6.0, 16.0);
    for (int k = 0; k < rowCount; ++k)
    {
        const double t = static_cast<double>(k) / std::max(1, rowCount - 1);
        ws[k] = std::max(0.0, peak * (1.0 - 0.6 * t) + rnd(-1.2, 1.2));
        cnr[k] = -8.0 - 28.0 * t + rnd(-2.0, 2.0); // 远端越来越差
    }
    chart.updateWS(ws);
    chart.updateCNR(cnr);
}

// ── 云台角度图：按 0.5 s 采样灌满 2 分钟的窗（与 AngleChartItem::kWindowSec 对齐）──
// **这张图不接设备也能看**（轴在 ctor 里就有有效范围），是眼下唯一能完整验证的一张。
inline void fillAngle(QObject *obj)
{
    auto *chartPtr = qobject_cast<GMBAngleChart *>(obj);
    if (!chartPtr)
        return;
    GMBAngleChart &chart = *chartPtr;
    const double now = QDateTime::currentMSecsSinceEpoch() / 1000.0;
    constexpr double kWindowSec = 120.0;
    constexpr double kStep = 0.5;
    double pan = rnd(0.0, 360.0);
    double tilt = rnd(10.0, 80.0);
    for (double t = now - kWindowSec; t <= now; t += kStep)
    {
        pan = std::fmod(pan + rnd(-1.2, 1.8) + 360.0, 360.0);
        tilt = std::clamp(tilt + rnd(-0.6, 0.6), 0.0, 90.0);
        // 世界角偶尔缺席（反解够不着）⇒ NaN ⇒ 曲线在该处断开
        const bool lost = QRandomGenerator::global()->bounded(40) == 0;
        const double nan = std::nan("");
        chart.append(t, pan, tilt, lost ? nan : std::fmod(pan + 12.0, 360.0), lost ? nan : tilt * 0.95);
    }
}

// 追加一拍
inline void pushAngle(QObject *obj)
{
    auto *chartPtr = qobject_cast<GMBAngleChart *>(obj);
    if (!chartPtr)
        return;
    GMBAngleChart &chart = *chartPtr;
    const double t = QDateTime::currentMSecsSinceEpoch() / 1000.0;
    const double pan = rnd(0.0, 360.0);
    const double tilt = rnd(0.0, 90.0);
    chart.append(t, pan, tilt, std::fmod(pan + 12.0, 360.0), tilt * 0.95);
}

} // namespace ChartDemo
