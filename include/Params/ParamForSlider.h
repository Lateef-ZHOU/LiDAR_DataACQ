#pragma once
#include <functional>
#include <QLabel>
#include <QPointer>
#include <QSignalBlocker>
#include <QSlider>
#include <QString>

// ============================================================
// IntParamForSlider —— 整数滑块参数
//
// 构造时内建 QLabel + QSlider（水平方向，无 parent），信号一次性连接。
// UI 层通过 label() / slider() 取指针后放入布局。
// onChanged(callback) 注册值变化回调，替代原 bindTo。
// ============================================================

class IntParamForSlider {
public:
    explicit IntParamForSlider(const QString &text,
                               const int defaultValue, const int min, const int max, const int step = 1)
        : text_(text)
          , min_(min), max_(max)
          , step_(step > 0 ? step : 1)
          , value_(clamp(defaultValue))
          , label_(new QLabel(text))
          , slider_(new QSlider(Qt::Horizontal)) {
        slider_->setMinimum(min_);
        slider_->setMaximum(max_);
        slider_->setSingleStep(step_);
        slider_->setValue(value_);

        connection_ = QObject::connect(
            slider_, &QSlider::valueChanged, slider_,
            [this](const int v) {
                value_ = clamp(v);
                if (callback_) { callback_(value_); }
            });
    }

    ~IntParamForSlider() {
        if (connection_) { (void) QObject::disconnect(connection_); }
        if (label_ && !label_->parent()) { delete label_; }
        if (slider_ && !slider_->parent()) { delete slider_; }
    }

    IntParamForSlider(const IntParamForSlider &) = delete;

    IntParamForSlider &operator=(const IntParamForSlider &) = delete;

    IntParamForSlider(IntParamForSlider &&) = delete;

    IntParamForSlider &operator=(IntParamForSlider &&) = delete;

    [[nodiscard]] bool isValid() const { return value_ >= min_ && value_ <= max_; }
    [[nodiscard]] int value() const { return value_; }
    [[nodiscard]] int min() const { return min_; }
    [[nodiscard]] int max() const { return max_; }
    [[nodiscard]] int step() const { return step_; }
    [[nodiscard]] QString text() const { return text_; }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QSlider *slider() const { return slider_; }

    void setText(const QString &text) {
        text_ = text;
        if (label_) { label_->setText(text_); }
    }

    void setValue(const int v) {
        value_ = clamp(v);
        if (slider_) {
            QSignalBlocker blocker(slider_);
            slider_->setValue(value_);
        }
    }

    void onChanged(std::function<void(int)> callback) { callback_ = std::move(callback); }

private:
    [[nodiscard]] int clamp(const int v) const {
        if (v < min_) { return min_; }
        if (v > max_) { return max_; }
        return v;
    }

    QString text_;
    int min_;
    int max_;
    int step_;
    int value_;
    QPointer<QLabel> label_;
    QPointer<QSlider> slider_;
    QMetaObject::Connection connection_;
    std::function<void(int)> callback_;
};
