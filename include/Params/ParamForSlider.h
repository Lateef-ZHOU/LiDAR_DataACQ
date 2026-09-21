#pragma once
#include <functional>
#include <QLabel>
#include <QObject>
#include <QPointer>
#include <QList>
#include <QSlider>
#include <QWidget>

// ============================================================
// IntParamForSlider —— 整数滑块参数
//
// 构造时内建 QLabel + QSlider（水平方向，无 parent），信号一次性连接。
// UI 层通过 label() / slider() 取指针后放入布局。
// 值变化时发出 valueChanged 信号。
// ============================================================

class IntParamForSlider final : public QObject {
    Q_OBJECT
public:
    explicit IntParamForSlider(const QString &text, const int defaultValue, const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {},
                               const int step = 1, QObject *parent = nullptr)
        : QObject(parent),
          label_(new QLabel(text)),
          slider_(new QSlider(Qt::Horizontal)),
          messageCallback_(std::move(messageCallback)) {
        slider_->setMinimum(min);
        slider_->setMaximum(max);
        slider_->setSingleStep(step);
        slider_->setValue(defaultValue);

        connect(slider_, &QSlider::valueChanged, this, &IntParamForSlider::onSliderChanged);
    }

    ~IntParamForSlider() override = default;

    IntParamForSlider(const IntParamForSlider &) = delete;
    IntParamForSlider &operator=(const IntParamForSlider &) = delete;
    IntParamForSlider(IntParamForSlider &&) = delete;
    IntParamForSlider &operator=(IntParamForSlider &&) = delete;

    [[nodiscard]] int value() const { return slider_->value(); }
    [[nodiscard]] int rangeMin() const { return slider_->minimum(); }
    [[nodiscard]] int rangeMax() const { return slider_->maximum(); }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QSlider *slider() const { return slider_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**迁 QML 时这一族口连同工厂一起删**，值内核不动。
    [[nodiscard]] QList<QWidget *> editors() const { return {slider_}; }

    void setValue(const int v) const {
        QSignalBlocker blocker(slider_);
        slider_->setValue(v);
    }

signals:
    void valueChanged(const int &value);

private:
    // valueChanged 槽体（PMF 接入，接收方=本对象 → ~QObject 自动断连，零捕获、无手动 disconnect）
    void onSliderChanged(const int v) {
        emit valueChanged(v);
        if (label_ && messageCallback_) { messageCallback_(label_->text() + "：" + QString::number(v)); }
    }

    QPointer<QLabel> label_;
    QPointer<QSlider> slider_;
    std::function<void(const QString &)> messageCallback_;
};
