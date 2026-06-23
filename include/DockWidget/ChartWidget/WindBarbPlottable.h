#pragma once
#include "qcustomplot.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// ============================================================
// WindBarbPlottable — 风羽图（时间×高度，每格一根风羽）
//
// 整张图就这一个 QCPAbstractPlottable 子类：自持全部数据、一次 draw() 把所有可见
// 风羽用 QPainter 画出来。单根风羽不是对象、不继承任何类——只是矩阵里的几个 float，
// 零指针成员、连续内存、零碎片。
//
// 数据模型：扁平环形矩阵。一次风廓线反演 = 一列（一个时刻 × 一列高度档上的 speed/dir）。
//   time_   [W]      每列时间（秒，QCPAxisTickerDateTime 口径）
//   height_ [H]      共享高度网格（首列设定，假定逐列一致）
//   speed_  [W*H]    行优先 [col*H + h]
//   dir_    [W*H]    风向（度，气象“来向”，真北顺时针；占位 draw 里转屏幕角）
//   head_/count_     环形：head 指最旧列，满则新列覆盖最旧、head 前移（O(1) 移位）
//
// 投喂：worker 算完一轮 → invokeMethod hop 到 GUI 线程 appendColumn（与 updateWS 同套路），
//   环形矩阵全程只 GUI 线程碰。
//
// 抽稀 + 定大小（每帧现算，见 draw）：时间窗/高度窗 = 两轴 range，铺满图床；按 maxHoriz/
//   maxVert 双向抽稀敲定显示数量，横/纵可行间距各 = 图床宽高 / 显示数量，风羽大小取两者较
//   小（× fillFactor 留缝）。窗口一变 → 轴 range 变 → 步长/大小自动重算，无需专门信道。
//
// 渲染：风速 → 羽毛分解（满羽 kFullFeatherSpeed=4m/s、半羽 kHalfFeatherSpeed=2m/s，
//   ≥kMaxSpeed=24 即满羽 6 根并封顶）；颜色蓝→红随风速升高、≥kMaxSpeed 恒红。三个阈值是
//   常量，师兄档位表若有出入只改它们即可。
// ============================================================

struct WindBarbConfig
{
    int heightBins;          // H：高度档数（固定网格，来自门数）
    int maxColumns;          // W：最大列数（时间窗容量），满则环形覆盖最旧
    double fillFactor = 0.8; // 风羽大小 = min(横,纵间距) × 此值，留缝防相切
};

class WindBarbPlottable : public QCPAbstractPlottable
{
    Q_OBJECT
public:
    WindBarbPlottable(QCPAxis *keyAxis, QCPAxis *valueAxis, const WindBarbConfig &cfg);

public slots:
    // [GUI] 追加一列（worker 算完一轮风廓线 → invokeMethod 到此）。height/speed/dir 长度须 ≥ H；
    //   首列设定共享高度网格。满则覆盖最旧列。timeKey = 秒（dt.toSecsSinceEpoch()）。
    void appendColumn(double timeKey, const QVector<double> &height,
                      const QVector<double> &speed, const QVector<double> &dir);
    void clearData();
    void setMaxBarbs(int maxHoriz, int maxVert); // 密度上限旋钮

public:
    // ── QCPAbstractPlottable 接口 ──
    double selectTest(const QPointF &pos, bool onlySelectPlottable,
                      QVariant *details = nullptr) const override;
    QCPRange getKeyRange(bool &foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    QCPRange getValueRange(bool &foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange &inKeyRange = QCPRange()) const override;

protected:
    void draw(QCPPainter *painter) override;
    void drawLegendIcon(QCPPainter *painter, const QRectF &rect) const override;

private:
    [[nodiscard]] int slotAt(int logicalCol) const { return (head_ + logicalCol) % cfg_.maxColumns; }

    // 占位渲染（待档位表填实）
    void drawBarb(QCPPainter *painter, double x, double y, double speed, double dirDeg,
                  double sizePx) const;
    [[nodiscard]] QColor colorForSpeed(double speed) const;

    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kMaxSpeed = 24.0;        // ≥此：满羽 + 恒红（6 根满羽 = 24/4）
    static constexpr double kFullFeatherSpeed = 4.0; // 一根满羽代表的风速 (m/s)
    static constexpr double kHalfFeatherSpeed = 2.0; // 一根半羽代表的风速 (m/s)

    WindBarbConfig cfg_;
    int maxHoriz_ = 200;
    int maxVert_ = 200;

    std::vector<double> time_;   // W
    std::vector<float> height_;  // H
    std::vector<float> speed_;   // W*H
    std::vector<float> dir_;     // W*H（度）
    int head_ = 0;
    int count_ = 0;
    bool heightSet_ = false;
};

// ============================================================
// WindBarbPlottable — inline 实现（header-only）
// ============================================================

inline WindBarbPlottable::WindBarbPlottable(QCPAxis *keyAxis, QCPAxis *valueAxis,
                                            const WindBarbConfig &cfg)
    : QCPAbstractPlottable(keyAxis, valueAxis), cfg_(cfg)
{
    time_.assign(cfg_.maxColumns, 0.0);
    height_.assign(cfg_.heightBins, 0.0f);
    speed_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins,
                  std::numeric_limits<float>::quiet_NaN());
    dir_.assign(static_cast<size_t>(cfg_.maxColumns) * cfg_.heightBins, 0.0f);
}

inline void WindBarbPlottable::appendColumn(double timeKey, const QVector<double> &height,
                                            const QVector<double> &speed, const QVector<double> &dir)
{
    const int H = cfg_.heightBins;
    if (speed.size() < H || dir.size() < H || height.size() < H)
        return; // 防御：列长不足，丢弃

    if (!heightSet_)
    {
        for (int h = 0; h < H; ++h)
            height_[h] = static_cast<float>(height[h]);
        heightSet_ = true;
    }

    int slot;
    if (count_ < cfg_.maxColumns)
        slot = (head_ + count_++) % cfg_.maxColumns; // 未满，尾部追加
    else
    {
        slot = head_;                              // 满，覆盖最旧列
        head_ = (head_ + 1) % cfg_.maxColumns;     // head 前移
    }
    time_[slot] = timeKey;
    const size_t base = static_cast<size_t>(slot) * H;
    for (int h = 0; h < H; ++h)
    {
        speed_[base + h] = static_cast<float>(speed[h]);
        dir_[base + h] = static_cast<float>(dir[h]);
    }

    if (parentPlot())
        parentPlot()->replot(QCustomPlot::rpQueuedReplot);
}

inline void WindBarbPlottable::clearData()
{
    head_ = 0;
    count_ = 0;
    heightSet_ = false;
    if (parentPlot())
        parentPlot()->replot(QCustomPlot::rpQueuedReplot);
}

inline void WindBarbPlottable::setMaxBarbs(int maxHoriz, int maxVert)
{
    maxHoriz_ = std::max(1, maxHoriz);
    maxVert_ = std::max(1, maxVert);
    if (parentPlot())
        parentPlot()->replot(QCustomPlot::rpQueuedReplot);
}

inline double WindBarbPlottable::selectTest(const QPointF &, bool, QVariant *) const
{
    return -1.0; // 暂不支持选取
}

inline QCPRange WindBarbPlottable::getKeyRange(bool &foundRange, QCP::SignDomain) const
{
    if (count_ == 0)
    {
        foundRange = false;
        return {};
    }
    foundRange = true;
    return {time_[slotAt(0)], time_[slotAt(count_ - 1)]}; // 列按时间升序追加
}

inline QCPRange WindBarbPlottable::getValueRange(bool &foundRange, QCP::SignDomain, const QCPRange &) const
{
    if (!heightSet_)
    {
        foundRange = false;
        return {};
    }
    auto [lo, hi] = std::minmax_element(height_.begin(), height_.end());
    foundRange = true;
    return {*lo, *hi};
}

inline void WindBarbPlottable::draw(QCPPainter *painter)
{
    if (count_ == 0 || !heightSet_)
        return;
    const int H = cfg_.heightBins;

    // ── 可见列 [c0, c1]（时间窗 = 键轴 range）──
    const QCPRange kr = keyAxis()->range();
    int c0 = 0;
    while (c0 < count_ && time_[slotAt(c0)] < kr.lower)
        ++c0;
    int c1 = count_ - 1;
    while (c1 >= 0 && time_[slotAt(c1)] > kr.upper)
        --c1;
    if (c0 > c1)
        return;
    const int horizVisible = c1 - c0 + 1;

    // ── 可见高度档 [v0, v1]（高度窗 = 值轴 range；height_ 升序）──
    const QCPRange vr = valueAxis()->range();
    int v0 = 0;
    while (v0 < H && height_[v0] < vr.lower)
        ++v0;
    int v1 = H - 1;
    while (v1 >= 0 && height_[v1] > vr.upper)
        --v1;
    if (v0 > v1)
        return;
    const int vertVisible = v1 - v0 + 1;

    // ── 双向抽稀 + 定大小 ──
    const int strideT = std::max(1, (horizVisible + maxHoriz_ - 1) / maxHoriz_);
    const int strideH = std::max(1, (vertVisible + maxVert_ - 1) / maxVert_);
    const int shownH = (horizVisible + strideT - 1) / strideT;
    const int shownV = (vertVisible + strideH - 1) / strideH;

    const QRect canvas = keyAxis()->axisRect()->rect(); // 图床（轴内绘图区）
    const double barbSize = std::min(static_cast<double>(canvas.width()) / std::max(1, shownH),
                                     static_cast<double>(canvas.height()) / std::max(1, shownV)) *
                            cfg_.fillFactor;

    // ── 跨步遍历绘制 ──
    for (int c = c0; c <= c1; c += strideT)
    {
        const int slot = slotAt(c);
        const double x = keyAxis()->coordToPixel(time_[slot]);
        const size_t base = static_cast<size_t>(slot) * H;
        for (int h = v0; h <= v1; h += strideH)
        {
            const float s = speed_[base + h];
            if (std::isnan(s))
                continue;
            const double y = valueAxis()->coordToPixel(height_[h]);
            drawBarb(painter, x, y, s, dir_[base + h], barbSize);
        }
    }
}

inline void WindBarbPlottable::drawBarb(QCPPainter *painter, double x, double y, double speed,
                                        double dirDeg, double sizePx) const
{
    QPen pen(colorForSpeed(speed));
    pen.setWidthF(1.4);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);

    // dirDeg = 气象“风的来向”(真北顺时针)。杆从数据点指向上风端；屏幕 y 向下 → 角度 (90-dir)、sin 取负。
    const double th = (90.0 - dirDeg) * kPi / 180.0;
    const double ux = std::cos(th), uy = -std::sin(th); // 杆方向（数据点 → 上风端/尾端）
    const double sx = -uy, sy = ux;                     // 羽毛伸出方向（杆的一侧）

    const QPointF basePt(x, y);                            // 数据点
    const QPointF tail(x + ux * sizePx, y + uy * sizePx); // 杆尾端（羽毛从这里向数据点方向排）
    painter->drawLine(basePt, tail);

    // 静风：小圈，无羽毛
    if (speed < kHalfFeatherSpeed * 0.5)
    {
        painter->drawEllipse(basePt, sizePx * 0.12, sizePx * 0.12);
        return;
    }

    // 风速 → 半羽单位（封顶 kMaxSpeed = 满羽）；满羽 = 2 个半羽单位。
    const int halfUnits = static_cast<int>(std::lround(std::min(speed, kMaxSpeed) / kHalfFeatherSpeed));
    const int full = halfUnits / 2;
    const int half = halfUnits % 2;

    const double featherLen = sizePx * 0.42;     // 满羽长度
    const double featherGap = sizePx * 0.15;     // 沿杆的羽毛间距
    const double skew = featherGap;              // 羽毛斜指尾端（沿杆分量）
    double pos = sizePx;                         // 从尾端起，向数据点方向递减

    const auto feather = [&](double lenScale) {
        const QPointF root(x + ux * pos, y + uy * pos);
        const QPointF tip(root.x() + sx * featherLen * lenScale + ux * skew,
                          root.y() + sy * featherLen * lenScale + uy * skew);
        painter->drawLine(root, tip);
    };

    for (int i = 0; i < full; ++i) { feather(1.0); pos -= featherGap; } // 满羽
    if (half)
    {
        if (full == 0) pos -= featherGap; // 仅半羽时离尾端留一格（气象惯例）
        feather(0.5);                     // 半羽
    }
}

inline QColor WindBarbPlottable::colorForSpeed(double speed) const
{
    // 蓝→红随风速升高：hue 240(蓝)→0(红) over [0, kMaxSpeed]，过青/绿/黄/橙；≥kMaxSpeed 恒红。
    const double t = std::clamp(speed / kMaxSpeed, 0.0, 1.0);
    return QColor::fromHsvF((240.0 / 360.0) * (1.0 - t), 0.85, 0.95);
}

inline void WindBarbPlottable::drawLegendIcon(QCPPainter *painter, const QRectF &rect) const
{
    painter->setPen(QPen(colorForSpeed(kMaxSpeed * 0.5), 1.4));
    painter->drawLine(rect.center() - QPointF(rect.width() * 0.3, 0),
                      rect.center() + QPointF(rect.width() * 0.3, 0));
}
