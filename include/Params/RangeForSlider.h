#pragma once
#include <functional>
#include <QLabel>
#include <QObject>
#include <QPointer>

#include "Widgets/RangeSlider.h"

// ============================================================
// IntRangeForSlider —— 整数范围滑块参数（RangeForLineEdit 的滑块孪生）
//
// 构造内建 QLabel + RangeSlider（双手柄，无 parent），信号一次性连接。UI 层通过
// label() / slider() 取指针放入布局。任一手柄变动发 rangeEdited(lower, upper)——与
// IntRangeForLineEdit 同名同签，便于把范围类 LineEdit 顶替成双滑块。
//
// 写法对齐 ParamForSlider（单值滑块）：非模板、int 专用（QSlider/本控件皆 int 值域），
// 值语义薄、UI 控件自持、PMF 具名槽接入（receiver=本对象 → ~QObject 自动断连）。
// ============================================================
class IntRangeForSlider final : public QObject
{
    Q_OBJECT
public:
    explicit IntRangeForSlider(const QString &text, const int defaultLower, const int defaultUpper,
                               const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {},
                               QObject *parent = nullptr)
        : QObject(parent),
          label_(new QLabel(text)),
          slider_(new RangeSlider(min, max, defaultLower, defaultUpper)),
          messageCallback_(std::move(messageCallback))
    {
        connect(slider_, &RangeSlider::rangeChanged, this, &IntRangeForSlider::onRangeChanged);
    }

    // 全幅初始：两手柄默认落在 [min, max] 两端（对应 IntRangeForLineEdit 的 3 参「自适应」档，
    // 但滑块无自适应语义，改为直接铺满量程）。
    explicit IntRangeForSlider(const QString &text, const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {},
                               QObject *parent = nullptr)
        : IntRangeForSlider(text, min, max, min, max, std::move(messageCallback), parent) {}

    ~IntRangeForSlider() override = default;

    IntRangeForSlider(const IntRangeForSlider &) = delete;
    IntRangeForSlider &operator=(const IntRangeForSlider &) = delete;
    IntRangeForSlider(IntRangeForSlider &&) = delete;
    IntRangeForSlider &operator=(IntRangeForSlider &&) = delete;

    [[nodiscard]] int lower() const { return slider_->lower(); }
    [[nodiscard]] int upper() const { return slider_->upper(); }
    [[nodiscard]] int rangeMin() const { return slider_->minimum(); }
    [[nodiscard]] int rangeMax() const { return slider_->maximum(); }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] RangeSlider *slider() const { return slider_; }

    void setLower(const int v) const
    {
        QSignalBlocker blocker(slider_);
        slider_->setLower(v);
    }
    void setUpper(const int v) const
    {
        QSignalBlocker blocker(slider_);
        slider_->setUpper(v);
    }

signals:
    void rangeEdited(const int &lower, const int &upper);

private:
    // rangeChanged 槽体（PMF 接入，接收方=本对象 → ~QObject 自动断连，零捕获、无手动 disconnect）
    void onRangeChanged(const int lower, const int upper)
    {
        emit rangeEdited(lower, upper);
        if (label_ && messageCallback_)
            messageCallback_(label_->text() + QStringLiteral("：[%1, %2]").arg(lower).arg(upper));
    }

    QPointer<QLabel> label_;
    QPointer<RangeSlider> slider_;
    std::function<void(const QString &)> messageCallback_;
};
