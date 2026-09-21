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
    // ── QML 皮（契约见 qml/common/ParamRow.qml 头注）：整数滑块 ──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(int value READ value NOTIFY skinChanged)
    Q_PROPERTY(int minimum READ rangeMin CONSTANT)
    Q_PROPERTY(int maximum READ rangeMax CONSTANT)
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

    // ── QML 皮的读口（值仍存在 QSlider 里，两张皮读同一份）──
    [[nodiscard]] QString kind() const { return QStringLiteral("int-slider"); }
    [[nodiscard]] QString labelText() const { return label_ ? label_->text() : QString(); }
    Q_INVOKABLE void slide(const int v) { if (slider_) slider_->setValue(v); }

    void setValue(const int v) {
        QSignalBlocker blocker(slider_);
        slider_->setValue(v);
        emit skinChanged(); // blocker 压住了控件那条路，QML 皮手动跟上
    }

signals:
    void valueChanged(const int &value);
    void skinChanged();

private:
    // valueChanged 槽体（PMF 接入，接收方=本对象 → ~QObject 自动断连，零捕获、无手动 disconnect）
    void onSliderChanged(const int v) {
        emit valueChanged(v);
        emit skinChanged();
        if (label_ && messageCallback_) { messageCallback_(label_->text() + "：" + QString::number(v)); }
    }

    QPointer<QLabel> label_;
    QPointer<QSlider> slider_;
    std::function<void(const QString &)> messageCallback_;
};
