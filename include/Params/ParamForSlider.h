#pragma once
#include <functional>
#include <QLabel>
#include <QPointer>
#include <QSignalBlocker>
#include <QSlider>

// ============================================================
// IntParamForSlider —— 整数滑块参数
//
// 构造时内建 QLabel + QSlider（水平方向，无 parent），信号一次性连接。
// UI 层通过 label() / slider() 取指针后放入布局。
// 构造函数回调参数在值变化时调用，替代原 bindTo / onChanged。
// ============================================================

class IntParamForSlider {
public:
    explicit IntParamForSlider(const QString &text, const int defaultValue, const int min, const int max,
                               std::function<void(int)> callback,
                               std::function<void(const QString &)> messageCallback = {},
                               const int step = 1) : label_(new QLabel(text)),
                                                     slider_(new QSlider(Qt::Horizontal)),
                                                     callback_(std::move(callback)),
                                                     messageCallback_(std::move(messageCallback)) {
        slider_->setMinimum(min);
        slider_->setMaximum(max);
        slider_->setSingleStep(step);
        slider_->setValue(defaultValue);

        connection_ = QObject::connect(slider_, &QSlider::valueChanged, slider_, [this](const int v) {
            if (callback_) { callback_(v); }
            if (label_ && messageCallback_) { messageCallback_(label_->text() + "：" + QString::number(v)); }
        });
    }

    ~IntParamForSlider() {
        QObject::disconnect(connection_);
    }

    IntParamForSlider(const IntParamForSlider &) = delete;

    IntParamForSlider &operator=(const IntParamForSlider &) = delete;

    IntParamForSlider(IntParamForSlider &&) = delete;

    IntParamForSlider &operator=(IntParamForSlider &&) = delete;

    [[nodiscard]] int value() const { return slider_->value(); }
    [[nodiscard]] int rangeMin() const { return slider_->minimum(); }
    [[nodiscard]] int rangeMax() const { return slider_->maximum(); }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QSlider *slider() const { return slider_; }

    void setValue(const int v) const {
        QSignalBlocker blocker(slider_);
        slider_->setValue(v);
    }

private:
    QPointer<QLabel> label_;
    QPointer<QSlider> slider_;
    QMetaObject::Connection connection_;
    std::function<void(int)> callback_;
    std::function<void(const QString &)> messageCallback_;
};
