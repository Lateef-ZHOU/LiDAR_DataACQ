#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <type_traits>
#include <QLabel>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSlider>
#include <QString>
#include <QTimer>
#include <QWidget>

// ============================================================
// 单值滑块参数对象（全部定义于本文件）
//
// 层次结构（Base + 模板基类 + 具体类，connect 收敛到 Base）——与本目录其余几族同形：
//
//   ParamForSliderBase : QObject      ← label_/slider_/messageCallback_/静置计时器/connect/纯虚槽
//     └─ ParamForSlider<T>            ← 类型化存取 + 文字格式
//          ├─ IntParamForSlider       （整数档：Pelco-D 的速度字节那种）
//          └─ DoubleParamForSlider    （定步长的实数：铭辰的速度是 0.1 °/s 量化的）
//
// **滑块内核恒为整数**（QSlider 就是整数的），模板层只做"第几格 ↔ 实际值"的换算：
// 格子 = 值 / 步长。于是 [min, max] 得落在步长的格点上——**量化本来就是协议给的**
// （铭辰速度码 0~400、分辨率 0.1 °/s），不是我们额外加的限制。
//
// **一手一停，分开报**（2026-09-21 用户：拖一次滑块刷一屏日志）：
//   · 跟手的只有 skinChanged —— 旁边那个数字要跟着拇指走，这条不能省；
//   · 类型化的 valueChanged 与日志**等滑停了再发一次**（kSettleMs 没有新动作即算滑完）。
// 用"静置计时器"而不是接控件的 sliderReleased：键盘方向键、滚轮、QML 那头的拖动
// 都不发 sliderReleased，而静置这条判据三种路子通吃，两张皮也不必各写一份。
// ============================================================

// ============================================================
// ParamForSliderBase — 非模板 QObject 基类：持 UI 控件 + connect + 虚槽 + 滑停判据
// ============================================================
class ParamForSliderBase : public QObject
{
    Q_OBJECT
    // ── QML 皮（契约见 qml/ParamRow.qml 头注）：整数档与实数档共用一形，一律按实数交 ──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(qreal value READ rawValue NOTIFY skinChanged)
    Q_PROPERTY(qreal minimum READ minimum CONSTANT)
    Q_PROPERTY(qreal maximum READ maximum CONSTANT)
    Q_PROPERTY(qreal stepSize READ step CONSTANT)
    Q_PROPERTY(QString valueText READ valueText NOTIFY skinChanged) // 读数（小数位归具体类）
public:
    static constexpr int kSettleMs = 250; // 多久没动算"滑完了"

    explicit ParamForSliderBase(const QString &text, const double defaultValue, const double min, const double max,
                                const double step, std::function<void(const QString &)> messageCallback,
                                QObject *parent = nullptr)
        : QObject(parent), labelText_(text), step_(step > 0.0 ? step : 1.0), label_(new QLabel(text)),
          slider_(new QSlider(Qt::Horizontal)), messageCallback_(std::move(messageCallback))
    {
        // 滑块量程用"第几格"表示：格子 = 值 / 步长。两端按步长取整——量程本就该落在格点上。
        const int lo = toStep(min);
        const int hi = std::max(lo, toStep(max));
        slider_->setMinimum(lo);
        slider_->setMaximum(hi);
        slider_->setSingleStep(1);
        slider_->setPageStep(std::max(1, (hi - lo) / 10));
        slider_->setValue(std::clamp(toStep(defaultValue), lo, hi));

        settle_.setSingleShot(true);
        settle_.setInterval(kSettleMs);
        connect(slider_, &QSlider::valueChanged, this, &ParamForSliderBase::onSliderMoved);
        connect(&settle_, &QTimer::timeout, this, &ParamForSliderBase::onSettled);
    }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QSlider *slider() const { return slider_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂。
    // **2026-09-22 工厂已随迁 QML 删除**（摆放归 qml/ParamRow.qml），这一族口遂全仓无人调用；
    // **控件本身还不能删**——滑块的值就存在控件里，那是改造不是清理。
    [[nodiscard]] QList<QWidget *> editors() const { return {slider_}; }

    // ── QML 皮的读口（当前值仍存在 QSlider 里，两张皮读同一份）──
    [[nodiscard]] QString kind() const { return QStringLiteral("slider"); }
    [[nodiscard]] QString labelText() const { return labelText_; }
    [[nodiscard]] double step() const { return step_; }
    [[nodiscard]] double minimum() const { return slider_ ? slider_->minimum() * step_ : 0.0; }
    [[nodiscard]] double maximum() const { return slider_ ? slider_->maximum() * step_ : 0.0; }
    [[nodiscard]] double rawValue() const { return slider_ ? slider_->value() * step_ : 0.0; }
    [[nodiscard]] virtual QString valueText() const = 0;
    // QML 拖完一格：走的还是控件那条路（setValue → valueChanged → 同一个提交流程）。
    Q_INVOKABLE void slide(const double v)
    {
        if (slider_)
            slider_->setValue(std::clamp(toStep(v), slider_->minimum(), slider_->maximum()));
    }

signals:
    void skinChanged(); // 跟手：旁边那个数字要跟着拇指走

protected:
    // 滑停了：具体类在此发自己那个类型化的 valueChanged（Q_OBJECT 不能模板化，信号只能落在叶子）。
    virtual void onSettledValue() = 0;

    [[nodiscard]] int toStep(const double v) const { return static_cast<int>(std::lround(v / step_)); }

    QString labelText_;
    double step_;
    QPointer<QLabel> label_;
    QPointer<QSlider> slider_;
    QTimer settle_; // 滑停判据（见类注）
    std::function<void(const QString &)> messageCallback_;

private:
    void onSliderMoved(int)
    {
        emit skinChanged();
        settle_.start(); // 重新计时：还在动就一直往后推
    }

    void onSettled()
    {
        onSettledValue();
        if (messageCallback_)
            messageCallback_(labelText_ + QStringLiteral("：") + valueText());
    }
};

// ============================================================
// ParamForSlider<T> — 模板基类：类型化存取 + 文字格式
// ============================================================
template <typename T>
class ParamForSlider : public ParamForSliderBase
{
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, double>,
                  "ParamForSlider<T>: T must be int or double");

public:
    explicit ParamForSlider(const QString &text, const T defaultValue, const T min, const T max, const double step,
                            std::function<void(const T &)> callback,
                            std::function<void(const QString &)> messageCallback, QObject *parent = nullptr)
        : ParamForSliderBase(text, static_cast<double>(defaultValue), static_cast<double>(min),
                             static_cast<double>(max), step, std::move(messageCallback), parent),
          callback_(std::move(callback))
    {
    }

    ~ParamForSlider() override = default;

    [[nodiscard]] T value() const { return static_cast<T>(rawValue()); }
    [[nodiscard]] T rangeMin() const { return static_cast<T>(minimum()); }
    [[nodiscard]] T rangeMax() const { return static_cast<T>(maximum()); }

    // 程序改值：压住控件那条路（不走回调、不记日志），QML 皮手动跟上。
    void setValue(const T v)
    {
        if (!slider_)
            return;
        const QSignalBlocker blocker(slider_);
        slider_->setValue(std::clamp(toStep(static_cast<double>(v)), slider_->minimum(), slider_->maximum()));
        emit skinChanged();
    }

    [[nodiscard]] QString valueText() const override { return toString(value()); }

protected:
    void onSettledValue() override
    {
        if (callback_)
            callback_(value());
    }

    [[nodiscard]] virtual QString toString(T v) const = 0;

private:
    std::function<void(const T &)> callback_;
};

// ------------------------------------------------------------
// IntParamForSlider —— 整数档（步长恒 1；Pelco-D 的速度字节那种）
// ------------------------------------------------------------
class IntParamForSlider final : public ParamForSlider<int>
{
    Q_OBJECT
public:
    explicit IntParamForSlider(const QString &text, const int defaultValue, const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {}, const int step = 1,
                               QObject *parent = nullptr)
        : ParamForSlider<int>(text, defaultValue, min, max, step > 0 ? step : 1,
                              [this](const int &v) { emit valueChanged(v); }, std::move(messageCallback), parent)
    {
    }

signals:
    // **滑停了才发**（2026-09-21 用户：拖的时候一路刷日志）。见基类头注。
    void valueChanged(const int &value);

private:
    [[nodiscard]] QString toString(const int v) const override { return QString::number(v); }
};

// ------------------------------------------------------------
// DoubleParamForSlider —— 定步长的实数档（铭辰的速度：协议分辨率 0.1 °/s）
//
// 小数位由步长反推：0.1 → 一位，0.01 → 两位，≥1 → 不留小数。
// ------------------------------------------------------------
class DoubleParamForSlider final : public ParamForSlider<double>
{
    Q_OBJECT
public:
    explicit DoubleParamForSlider(const QString &text, const double defaultValue, const double min, const double max,
                                  const double step, std::function<void(const QString &)> messageCallback = {},
                                  QObject *parent = nullptr)
        : ParamForSlider<double>(text, defaultValue, min, max, step,
                                 [this](const double &v) { emit valueChanged(v); }, std::move(messageCallback),
                                 parent),
          decimals_(decimalsFor(step))
    {
    }

signals:
    void valueChanged(const double &value);

private:
    [[nodiscard]] QString toString(const double v) const override { return QString::number(v, 'f', decimals_); }

    // 步长乘到 ≥1 所需的位数即小数位（0.999 是防 0.1 在二进制里差一点点）
    [[nodiscard]] static int decimalsFor(const double step)
    {
        for (int d = 0; d < 4; ++d)
            if (step * std::pow(10.0, d) >= 0.999)
                return d;
        return 4;
    }

    int decimals_;
};
