#pragma once
#include <algorithm>
#include <cmath>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QWidget>

// ============================================================
// RangeSlider —— 双手柄水平范围滑块（Qt Widgets 无内置，手写）
//
// QSlider 只有单手柄；本控件给两个手柄（下限/上限），按下就近手柄后拖动，lower ≤ upper 恒成立、
// 二者都夹在 [minimum, maximum]。任一手柄变动（含 setRangeLimits 因量程变化被动夹动）发
// rangeChanged(lower, upper)。纯 QPainter 绘制（凹槽 + 选中区间高亮 + 两个圆手柄），配色取自
// 调色板随明暗主题走。
//
// 值域用 **qint64** 存：功率谱计数（vtkUnsignedLongLongArray，越 2^31）、绝对时间窗（epoch 毫秒，
// 更是远越 2^31）都要 64 位；int 消费方隐式够用。Q_OBJECT 不能模板化，故 widget 层不做模板、
// 统一 qint64；类型语义（int / qint64）由 Params/RangeForSlider.h 的模板层承担。
// ============================================================
class RangeSlider : public QWidget
{
    Q_OBJECT
public:
    RangeSlider(qint64 min, qint64 max, qint64 lower, qint64 upper, QWidget *parent = nullptr)
        : QWidget(parent),
          min_(min), max_(std::max(min, max)),        // 成员按声明序初始化：min_→max_→lower_→upper_，
          lower_(std::clamp(lower, min_, max_)),       // 故 lower_ 可引用已定的 min_/max_、
          upper_(std::clamp(upper, lower_, max_))      // upper_ 可引用已定的 lower_（下界收敛，恒 lower≤upper）
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    [[nodiscard]] qint64 minimum() const { return min_; }
    [[nodiscard]] qint64 maximum() const { return max_; }
    [[nodiscard]] qint64 lower() const { return lower_; }
    [[nodiscard]] qint64 upper() const { return upper_; }

    // 设定值域上下界（量程可随数据动态变化：功率谱自适应、时间窗滚动等）。新界可能与现有
    // lower/upper 干涉（尤其量程收窄时），故就近夹回；若因此改动了 lower/upper，重绘后再
    // emit rangeChanged，让消费方（视图）跟上——这是动态量程能用起来的关键。
    void setRangeLimits(qint64 min, qint64 max)
    {
        min_ = min;
        max_ = std::max(min, max);
        const qint64 lo = std::clamp(lower_, min_, max_);
        const qint64 hi = std::clamp(upper_, lo, max_);
        const bool moved = lo != lower_ || hi != upper_;
        lower_ = lo;
        upper_ = hi;
        update();
        if (moved)
            emit rangeChanged(lower_, upper_);
    }

    void setLower(qint64 v)
    {
        v = std::clamp(v, min_, upper_);
        if (v == lower_)
            return;
        lower_ = v;
        update();
        emit rangeChanged(lower_, upper_);
    }
    void setUpper(qint64 v)
    {
        v = std::clamp(v, lower_, max_);
        if (v == upper_)
            return;
        upper_ = v;
        update();
        emit rangeChanged(lower_, upper_);
    }

    [[nodiscard]] QSize sizeHint() const override { return {160, 24}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {60, 24}; }

signals:
    void rangeChanged(qint64 lower, qint64 upper);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette pal = palette();
        const double cy = height() / 2.0;
        const double xl = valueToX(lower_), xu = valueToX(upper_);

        // 凹槽（整条）
        p.setPen(QPen(pal.color(QPalette::Mid), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(trackLeft(), cy), QPointF(trackRight(), cy));
        // 选中区间高亮
        p.setPen(QPen(pal.color(QPalette::Highlight), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(xl, cy), QPointF(xu, cy));
        // 两个圆手柄（描边=高亮色、填充=底色）
        p.setPen(QPen(pal.color(QPalette::Highlight), 1.5));
        p.setBrush(pal.color(QPalette::Base));
        p.drawEllipse(QPointF(xl, cy), kRadius - 1, kRadius - 1);
        p.drawEllipse(QPointF(xu, cy), kRadius - 1, kRadius - 1);
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        const double x = e->position().x();
        const double xl = valueToX(lower_), xu = valueToX(upper_);
        // 手柄重合时按点击侧决定抓谁（好把二者分开）；否则抓就近的。
        if (lower_ == upper_)
            active_ = (x < xl) ? Lower : Upper;
        else
            active_ = (std::abs(x - xl) <= std::abs(x - xu)) ? Lower : Upper;
        moveActiveTo(x);
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (active_ != None && (e->buttons() & Qt::LeftButton))
            moveActiveTo(e->position().x());
    }
    void mouseReleaseEvent(QMouseEvent *) override { active_ = None; }

private:
    enum Handle { None, Lower, Upper };

    [[nodiscard]] double trackLeft() const { return kRadius; }
    [[nodiscard]] double trackRight() const { return width() - kRadius; }
    [[nodiscard]] double span() const { return static_cast<double>(std::max<qint64>(1, max_ - min_)); }

    [[nodiscard]] double valueToX(qint64 v) const
    {
        const double t = static_cast<double>(v - min_) / span();
        return trackLeft() + t * (trackRight() - trackLeft());
    }
    [[nodiscard]] qint64 xToValue(double x) const
    {
        const double t = (x - trackLeft()) / std::max(1.0, trackRight() - trackLeft());
        return min_ + std::llround(std::clamp(t, 0.0, 1.0) * span());
    }

    void moveActiveTo(double x)
    {
        const qint64 v = xToValue(x);
        if (active_ == Lower)
            setLower(v);
        else if (active_ == Upper)
            setUpper(v);
    }

    static constexpr double kRadius = 7.0; // 手柄半径（px）；左右轨道各留此宽

    qint64 min_, max_, lower_, upper_;
    Handle active_ = None;
};
