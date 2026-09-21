#pragma once
#include <functional>
#include <QLabel>
#include <QObject>
#include <QPointer>
#include <QList>
#include <QSlider>
#include <QTimer>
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

        settle_.setSingleShot(true);
        settle_.setInterval(kSettleMs);
        connect(slider_, &QSlider::valueChanged, this, &IntParamForSlider::onSliderChanged);
        connect(&settle_, &QTimer::timeout, this, &IntParamForSlider::onSettled);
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

    static constexpr int kSettleMs = 250; // 多久没动算"滑完了"

signals:
    // **滑停了才发**（2026-09-21 用户：拖的时候一路刷日志）。见 onSliderChanged 的注。
    void valueChanged(const int &value);
    void skinChanged(); // 这一个是跟手的：旁边那个数字要跟着拇指走

private:
    // valueChanged 槽体（PMF 接入，接收方=本对象 → ~QObject 自动断连，零捕获、无手动 disconnect）
    //
    // **一手一停，分开报**（2026-09-21 用户：拖一次滑块刷一屏日志）：
    //   · 跟手的只有 skinChanged —— 旁边那个数字要跟着拇指走，这条不能省；
    //   · valueChanged 与日志**等滑停了再发一次**（kSettleMs 没有新动作即算滑完）。
    // 用"静置计时器"而不是接控件的 sliderReleased：键盘方向键、滚轮、QML 那头的拖动
    // 都不发 sliderReleased，而静置这条判据三种路子通吃，两张皮也不必各写一份。
    void onSliderChanged(const int) {
        emit skinChanged();
        settle_.start(); // 重新计时：还在动就一直往后推
    }

    void onSettled() {
        const int v = value();
        emit valueChanged(v);
        if (label_ && messageCallback_) { messageCallback_(label_->text() + "：" + QString::number(v)); }
    }

    QPointer<QLabel> label_;
    QPointer<QSlider> slider_;
    QTimer settle_; // 滑停判据（见 onSliderChanged）
    std::function<void(const QString &)> messageCallback_;
};
