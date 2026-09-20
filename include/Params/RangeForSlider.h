#pragma once
#include <functional>
#include <type_traits>
#include <QLabel>
#include <QList>
#include <QWidget>
#include <QObject>
#include <QPointer>

#include "Widgets/RangeSlider.h"

// ============================================================
// 范围滑块参数对象（全部定义于本文件）—— RangeForLineEdit 的滑块孪生，同构三层：
//
//   RangeForSliderBase : QObject      ← label_/slider_/messageCallback_/connect/纯虚槽
//     └─ RangeForSlider<T>            ← 类型化存取（T↔qint64 转换）+ onRangeChanged 消息
//          ├─ IntRangeForSlider
//          └─ Int64RangeForSlider
//
// widget（RangeSlider）统一 qint64 内核；模板层只做类型语义（int / qint64）与信号桥接。
// 变动发 rangeEdited(lower, upper)——与 IntRangeForLineEdit / Int64RangeForLineEdit 同名同签，
// 便于把范围类 LineEdit 顶替成双滑块。Q_OBJECT 不能模板化，故信号落在具体类、槽落在非模板 Base。
// ============================================================

// ============================================================
// RangeForSliderBase — 非模板 QObject 基类：持 UI 控件 + connect + 虚槽
// ============================================================
class RangeForSliderBase : public QObject
{
    Q_OBJECT
public:
    explicit RangeForSliderBase(const QString &text, qint64 min, qint64 max, qint64 lower, qint64 upper,
                                std::function<void(const QString &)> messageCallback, QObject *parent = nullptr)
        : QObject(parent),
          label_(new QLabel(text)),
          slider_(new RangeSlider(min, max, lower, upper)),
          messageCallback_(std::move(messageCallback))
    {
        connect(slider_, &RangeSlider::rangeChanged, this, &RangeForSliderBase::onRangeChanged);
    }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] RangeSlider *slider() const { return slider_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**迁 QML 时这一族口连同工厂一起删**，值内核不动。
    [[nodiscard]] QList<QWidget *> editors() const { return {slider_}; }

protected:
    // rangeChanged 的虚槽：TBase<T> override 里做 T 化 + 发具体信号 + 消息（详见 RangeForSlider<T>）。
    virtual void onRangeChanged(qint64 lower, qint64 upper) = 0;

    QPointer<QLabel> label_;
    QPointer<RangeSlider> slider_;
    std::function<void(const QString &)> messageCallback_;
};

// ============================================================
// RangeForSlider<T> — 模板基类：类型化存取 + 信号桥接
// ============================================================
template<typename T> class RangeForSlider : public RangeForSliderBase
{
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, qint64>,
                  "RangeForSlider<T>: T must be int or qint64");

public:
    explicit RangeForSlider(const QString &text, T defaultLower, T defaultUpper, T min, T max,
                            std::function<void(const T &, const T &)> callback,
                            std::function<void(const QString &)> messageCallback = {},
                            QObject *parent = nullptr)
        : RangeForSliderBase(text, min, max, defaultLower, defaultUpper, std::move(messageCallback), parent),
          callback_(std::move(callback)) {}

    virtual ~RangeForSlider() = default;

    [[nodiscard]] T lower() const { return static_cast<T>(slider_->lower()); }
    [[nodiscard]] T upper() const { return static_cast<T>(slider_->upper()); }
    [[nodiscard]] T rangeMin() const { return static_cast<T>(slider_->minimum()); }
    [[nodiscard]] T rangeMax() const { return static_cast<T>(slider_->maximum()); }

    void setLower(const T v) const
    {
        QSignalBlocker blocker(slider_);
        slider_->setLower(v);
    }
    void setUpper(const T v) const
    {
        QSignalBlocker blocker(slider_);
        slider_->setUpper(v);
    }
    // 动态量程：重夹 lower/upper，若被动变动则 slider 发 rangeChanged → onRangeChanged → 具体信号。
    // （功率谱自适应、时间窗滚动的入口；此处不屏蔽信号，正是要让视图跟上变动。）
    void setRangeLimits(const T min, const T max) const { slider_->setRangeLimits(min, max); }

protected:
    // 虚槽体（依赖 T：qint64→T 化 + 发具体信号）。callback_ 由具体类注入，emit 其类型化信号。
    void onRangeChanged(const qint64 lower, const qint64 upper) override
    {
        if (callback_)
            callback_(static_cast<T>(lower), static_cast<T>(upper));
        if (label_ && messageCallback_)
            messageCallback_(label_->text() + QStringLiteral("：[%1, %2]").arg(lower).arg(upper));
    }

private:
    std::function<void(const T &, const T &)> callback_;
};


// ------------------------------------------------------------
// IntRangeForSlider —— int 具体化
// ------------------------------------------------------------
class IntRangeForSlider final : public RangeForSlider<int>
{
    Q_OBJECT
public:
    // 固定范围：初始 handle 落在 [defaultLower, defaultUpper]
    explicit IntRangeForSlider(const QString &text, const int defaultLower, const int defaultUpper,
                               const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {},
                               QObject *parent = nullptr)
        : RangeForSlider<int>(text, defaultLower, defaultUpper, min, max,
                              [this](const int &l, const int &u) { emit rangeEdited(l, u); },
                              std::move(messageCallback), parent) {}

    // 全幅初始：两 handle 默认落在 [min, max] 两端
    explicit IntRangeForSlider(const QString &text, const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {},
                               QObject *parent = nullptr)
        : IntRangeForSlider(text, min, max, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const int &lower, const int &upper);
};


// ------------------------------------------------------------
// Int64RangeForSlider —— qint64 具体化（功率谱、时间窗等越 32 位值域）
// ------------------------------------------------------------
class Int64RangeForSlider final : public RangeForSlider<qint64>
{
    Q_OBJECT
public:
    explicit Int64RangeForSlider(const QString &text, const qint64 defaultLower, const qint64 defaultUpper,
                                 const qint64 min, const qint64 max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr)
        : RangeForSlider<qint64>(text, defaultLower, defaultUpper, min, max,
                                 [this](const qint64 &l, const qint64 &u) { emit rangeEdited(l, u); },
                                 std::move(messageCallback), parent) {}

    explicit Int64RangeForSlider(const QString &text, const qint64 min, const qint64 max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr)
        : Int64RangeForSlider(text, min, max, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const qint64 &lower, const qint64 &upper);
};
