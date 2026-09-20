#pragma once
#include "qcustomplot.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <limits>
#include <vector>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QPointer>
#include <QVBoxLayout>
#include <QVector>

#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForLineEdit.h"
#include "Params/RangeForSlider.h"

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
// 投喂：worker 发风廓线信号 → 官邸接到 WindBarbChart::appendColumn（GUI 线程）→ 面板 → 本类，
//   环形矩阵全程只 GUI 线程碰。
//
// **分工**（2026-09-14 与 2D 对齐）：本类地位同 QCPGraph——画布里的一个图元，只管数据与 draw()，
//   **不调重绘**（何时重绘由面板 / 模块决定）。抽稀上限 maxHoriz_ / maxVert_ 必须存成员：QCustomPlot 重绘时
//   才回调 draw()，那一刻无从传参。
//
// 抽稀 + 定大小（每帧现算，见 draw）：时间窗/高度窗 = 两轴 range，铺满图床；按 maxHoriz/
//   maxVert 双向抽稀敲定显示数量，横/纵格距各 = 图床宽高 / 显示数量。
// 独占空间模型：数据点 = 杆中点(旋转原点)，风羽绕它转一圈扫出一个圆（半径 = 最远伸展 =
//   kBarbReach×杆长），取其外接正方形为「要求独占空间」，相邻不得干涉 → 边长 ≤ min(横格距,纵格距)。
//   于是 杆长 = min(横格距,纵格距) / (2·kBarbReach) × fillFactor（各向同性、与风向无关）。
//   窗口一变 → 轴 range 变 → 步长/大小自动重算，无需专门信道。
//
// 渲染：风速 → 羽毛分解（满羽 kFullFeatherSpeed=4m/s、半羽 kHalfFeatherSpeed=2m/s，
//   ≥kMaxSpeed=24 即满羽 6 根并封顶）；颜色蓝→红随风速升高、≥kMaxSpeed 恒红。三个阈值是
//   常量，师兄档位表若有出入只改它们即可。
// ============================================================

struct WindBarbConfig
{
    int heightBins;          // H：高度档数（固定网格，来自门数）
    int maxColumns;          // W：最大列数（时间窗容量），满则环形覆盖最旧
    double fillFactor = 0.8; // 独占正方形占格距的比例，留缝防相切
};

class WindBarbPlottable : public QCPAbstractPlottable
{
public:
    WindBarbPlottable(QCPAxis *keyAxis, QCPAxis *valueAxis, const WindBarbConfig &cfg);

    // [GUI] 追加一列（面板转来）。height/speed/dir 长度须 ≥ H；首列设定共享高度网格。满则覆盖最旧列。
    //   timeKey = 秒（DateTime 轴口径）。不重绘。
    void appendColumn(double timeKey, const QVector<double> &height,
                      const QVector<double> &speed, const QVector<double> &dir);
    void setMaxBarbs(int maxHoriz, int maxVert); // 密度上限（draw 时读），不重绘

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
    // 风羽绕数据点(=杆中点)旋转的最远伸展 / 杆长：尾端满羽 tip 距中点 sqrt((L/2+skew)²+featherLen²)，
    // skew=0.15L、featherLen=0.42L → ≈0.77L；取 0.8 留点余量。独占正方形边长 = 2·kBarbReach·杆长。
    static constexpr double kBarbReach = 0.8;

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
}

inline void WindBarbPlottable::setMaxBarbs(int maxHoriz, int maxVert)
{
    maxHoriz_ = std::max(1, maxHoriz);
    maxVert_ = std::max(1, maxVert);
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
    // 独占正方形边长 = min(横格距,纵格距)×fillFactor；由「正方形 = 风羽外接圆」反推杆长。
    const double cell = std::min(static_cast<double>(canvas.width()) / std::max(1, shownH),
                                 static_cast<double>(canvas.height()) / std::max(1, shownV));
    const double barbSize = cell * cfg_.fillFactor / (2.0 * kBarbReach);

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

    // dirDeg = 气象“风的来向”(真北顺时针)。杆指向上风端；屏幕 y 向下 → 角度 (90-dir)、sin 取负。
    const double th = (90.0 - dirDeg) * kPi / 180.0;
    const double ux = std::cos(th), uy = -std::sin(th); // 杆方向（杆头 → 上风端/尾端）
    const double sx = -uy, sy = ux;                     // 羽毛伸出方向（杆的一侧）

    // 旋转原点 = 数据点 = 杆中点：杆头(无羽)、尾端(有羽)各朝相反方向伸出半根 sizePx，
    // 使 0°/90° 等各朝向的风羽都以数据点居中、同列对齐。
    const double halfLen = sizePx * 0.5;
    const QPointF center(x, y);                                 // 数据点 = 杆中点
    const QPointF headPt(x - ux * halfLen, y - uy * halfLen);   // 杆头（无羽端）
    const QPointF tail(x + ux * halfLen, y + uy * halfLen);     // 上风端（羽毛从这里向杆头方向排）
    painter->drawLine(headPt, tail);

    // 静风：小圈，无羽毛
    if (speed < kHalfFeatherSpeed * 0.5)
    {
        painter->drawEllipse(center, sizePx * 0.12, sizePx * 0.12);
        return;
    }

    // 风速 → 半羽单位（封顶 kMaxSpeed = 满羽）；满羽 = 2 个半羽单位。
    const int halfUnits = static_cast<int>(std::lround(std::min(speed, kMaxSpeed) / kHalfFeatherSpeed));
    const int full = halfUnits / 2;
    const int half = halfUnits % 2;

    const double featherLen = sizePx * 0.42;     // 满羽长度
    const double featherGap = sizePx * 0.15;     // 沿杆的羽毛间距
    const double skew = featherGap;              // 羽毛斜指尾端（沿杆分量）
    double pos = halfLen;                        // 从尾端(+halfLen)起，向杆头方向递减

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

// ============================================================
// WindBarbPanel — 风羽图容器（QCustomPlot，X=时间 / Y=高度）
//
// 一张图一个 WindBarbPlottable（自持环形矩阵）。本类是画布：建轴（时间轴 DateTime ticker、高度轴米）、主题。
// **数据 / 窗口 / 重绘三件分开**（2026-09-14 与 QCP2DPanel 对齐），由 WindBarbChart 自由组合：
//   · appendColumn(时刻, 列)：QDateTime 转秒后交图元追加一列，不重绘。
//   · setWindow(...)：只设窗口，不重绘——
//       时间窗「最近 N 分钟」：xRange = [max(数据起, 数据末 − N·60), 数据末]（跟着最新一列走，故数据到了也要重设）；
//       高度窗 yRange = [heightLo, heightHi]（米）；横 / 纵最多风羽数交图元，draw() 据此抽稀。
//   · 重绘：直接用继承来的 QCustomPlot::replot，不另包一层。
// 后续要绝对 from/to 框选时间，换 DateTimeRangeForLineEdit 即可。
// ============================================================
class WindBarbPanel : public QCustomPlot
{
    Q_OBJECT
public:
    explicit WindBarbPanel(const WindBarbConfig &cfg, QWidget *parent = nullptr)
        : QCustomPlot(parent)
    {
        barb_ = new WindBarbPlottable(xAxis, yAxis, cfg); // ctor 自动注册到本 plot

        auto ticker = QSharedPointer<QCPAxisTickerDateTime>::create();
        ticker->setDateTimeFormat("HH:mm:ss");
        xAxis->setTicker(ticker);
        xAxis->setLabel("时间");
        yAxis->setLabel("高度 (m)");
        axisRect()->setupFullAxesBox(true); // 四边 Box，与 2D 风速/CNR 图一致
        applyTheme();                       // 暗/浅主题随调色板（同 QCP2DPanel）
    }

public:
    // [GUI] 追加一列（经 WindBarbChart 转到此）。入参是本轮完成时刻的 QDateTime；
    // DateTime 轴以「秒数」为键，转换在此一处完成。不重绘。
    void appendColumn(const QDateTime &time, const QVector<double> &height,
                      const QVector<double> &speed, const QVector<double> &dir)
    {
        barb_->appendColumn(time.toMSecsSinceEpoch() / 1000.0, height, speed, dir);
    }

    // 只设窗口，不重绘。参数全由上层（WindBarbChart 读参数）传入，本类不缓存、不回报。
    // 时间窗 = 最近 timeWinMin 分钟；高度窗 = [heightLo, heightHi]（hi<=lo 则不设、保持现状）。
    void setWindow(int timeWinMin, int heightLo, int heightHi, int maxHoriz, int maxVert)
    {
        barb_->setMaxBarbs(maxHoriz, maxVert);
        bool found = false;
        const QCPRange kr = barb_->getKeyRange(found);
        if (found)
        {
            const double hi = kr.upper;
            const double lo = std::max(kr.lower, hi - static_cast<double>(std::max(1, timeWinMin)) * 60.0);
            xAxis->setRange(lo, hi);
        }
        if (heightHi > heightLo)
            yAxis->setRange(heightLo, heightHi);
    }

protected:
    // 主题切换（暗/浅）→ 重新上色，同 QCP2DPanel。
    void changeEvent(QEvent *event) override
    {
        QCustomPlot::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
            applyTheme();
    }

private:
    // 背景/轴/网格随调色板（Base=底色、WindowText=前景），box + 虚线网格风格与 2D 风速/CNR 图一致。
    void applyTheme()
    {
        const QPalette pal = palette();
        const QColor bg = pal.color(QPalette::Base);
        const QColor fg = pal.color(QPalette::WindowText);
        const QColor gridColor(qRound(bg.red() * 0.55 + fg.red() * 0.45),
                               qRound(bg.green() * 0.55 + fg.green() * 0.45),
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
        replot();
    }

    WindBarbPlottable *barb_ = nullptr; // 由本 QCustomPlot 拥有；窗口真源在 WindBarbChart 参数（抽稀上限图元须存，见其注释）
};

// ============================================================
// WindBarbChart — 风羽绘图模块 = WindBarbPanel（图）+ 底部控件条
//
// 与 3D 对齐：QCustomPlot 是绘图画布、不宜内嵌控件，故图单拆成 WindBarbPanel，本类 IS-A QWidget，竖直
// 排列 [面板撑满 + 底部控件条(时间窗/高度/横纵最多风羽)]。**自持参数**，ctor 内自连并推一次初始窗口。
// 上层只造出来摆位、把 worker 的风廓线信号接到 appendColumn。
// 组合面板三件：数据到了 = appendColumn + setWindow（时间窗跟最新一列走）+ replot；窗口参数变了 = setWindow + replot。
// ============================================================
class WindBarbChart : public QWidget
{
    Q_OBJECT
public:
    WindBarbChart(const WindBarbConfig &cfg, const int heightMax, const int maxVDefault, const int maxVMax,
                  const std::function<void(const QString &)> &m, QWidget *parent = nullptr)
        : QWidget(parent),
          timeMin_("时间窗（最近分钟）", 1440, 1, 1440, m),
          height_("高度范围（米）", 0, heightMax, 0, heightMax, m),
          maxBarbs_("最多风羽", "横向", 200, 10, 2000, "纵向", maxVDefault, 10, maxVMax, m),
          panel_(new WindBarbPanel(cfg))
    {
        connect(&timeMin_, &IntParamForLineEdit::valueEdited, this, &WindBarbChart::applyWindow);
        connect(&height_, &IntRangeForSlider::rangeEdited, this, &WindBarbChart::applyWindow);
        connect(&maxBarbs_, &DualIntParamForLineEdit::firstEdited, this, &WindBarbChart::applyWindow);
        connect(&maxBarbs_, &DualIntParamForLineEdit::secondEdited, this, &WindBarbChart::applyWindow);
        applyWindow(); // 初始按当前参数立好窗口

        // 底部控件条：时间窗 | 高度范围 | 最多风羽(横向|纵向)，各为一列「上 label + 下编辑框」，竖线分隔，一行。
        const auto column = [](QWidget *label, std::initializer_list<QWidget *> editors) {
            QFont lf = label->font();
            lf.setBold(true);
            label->setFont(lf); // 提示词加粗
            auto *w = new QWidget;
            auto *gv = new QVBoxLayout(w);
            gv->setContentsMargins(0, 0, 0, 0);
            gv->setSpacing(2);
            gv->addWidget(label);
            auto *ge = new QHBoxLayout;
            ge->setContentsMargins(0, 0, 0, 0);
            for (QWidget *e : editors) ge->addWidget(e);
            gv->addLayout(ge);
            return w;
        };
        const auto sep = [] {
            auto *line = new QFrame;
            line->setFrameShape(QFrame::VLine);
            line->setFrameShadow(QFrame::Sunken);
            return line;
        };
        auto *ctrl = new QWidget;
        auto *hc = new QHBoxLayout(ctrl);
        hc->setContentsMargins(8, 4, 8, 4);
        hc->addWidget(column(timeMin_.label(), {timeMin_.edit()}), 1);
        hc->addWidget(sep());
        hc->addWidget(column(height_.label(), {height_.slider()}), 1);
        hc->addWidget(sep());
        hc->addWidget(column(maxBarbs_.label(), {maxBarbs_.firstEdit(), maxBarbs_.secondEdit()}), 1);

        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->addWidget(panel_, 1);
        v->addWidget(ctrl);
    }

    // [GUI] 一轮风廓线到达（worker 信号经队列连接到此）：追加列 + 按当前参数重设窗口（时间窗跟最新一列走）+ 重绘。
    void appendColumn(const QDateTime &time, const QVector<double> &height,
                      const QVector<double> &speed, const QVector<double> &dir)
    {
        panel_->appendColumn(time, height, speed, dir);
        applyWindow();
    }

protected:
    // **不可见就不重画**（2026-09-20）：设备页没显示时照样每帧重画纯属白算，设备一多就是几倍的浪费。
    // 隐藏期间只记一个脏标志，切回来补画一次。（角度图早有这条，另外三张图一直漏着。）
    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        if (!stale_) return;
        stale_ = false;
        panel_->replot(QCustomPlot::rpQueuedReplot);
    }

private:
    // 读当前参数 → 设面板窗口 → 重绘。窗口真源只参数一份，面板不留副本、不回报 →
    // 结构上无 panel→控制 反向边，杜绝「数据改范围→触发重绘→再改范围」的环。
    // 各控件信号（valueEdited/rangeEdited/firstEdited/secondEdited）→ 无参槽；receiver=this → 析构自动断连。
    void applyWindow()
    {
        panel_->setWindow(timeMin_.value(), height_.lower(), height_.upper(),
                          maxBarbs_.first(), maxBarbs_.second());
        if (isVisible()) panel_->replot(QCustomPlot::rpQueuedReplot);
        else stale_ = true;
    }

    IntParamForLineEdit timeMin_;
    IntRangeForSlider height_;
    DualIntParamForLineEdit maxBarbs_; // 横向|纵向最多风羽（合成一个双值控件）
    QPointer<WindBarbPanel> panel_;
    bool stale_ = false; // 隐藏期间来过新列 / 新窗口，切回可见时补画
};
