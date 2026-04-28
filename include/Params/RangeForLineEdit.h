#pragma once
#include <functional>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <type_traits>

// ============================================================
// 整数范围参数（全部定义于本文件）
//
//   RangeForLineEdit<T>   ← T = int | qint64
//     ├─ IntRangeForLineEdit
//     └─ Int64RangeForLineEdit
//
// 构造时内建 QLabel + 两个 QLineEdit（无 parent），信号一次性连接。
// UI 层通过 label() / lowerEdit() / upperEdit() 取指针后放入布局。
// 构造函数中传入 callbackLower / callbackUpper，替代原 onLowerChanged / onUpperChanged。
// ============================================================

template<typename T> class RangeForLineEdit {
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, qint64>, "RangeForLineEdit<T>: T must be int or qint64");

public:
    // initialLower / initialUpper 由派生类在初始化列表中预先计算，
    // 以规避基类构造函数内无法调用纯虚函数的限制。
    explicit RangeForLineEdit(const QString &text, const T &defaultLower, const T &defaultUpper, const T &min,
                              const T &max, const QRegularExpression &pattern, const QString &initialMin,
                              const QString &initialMax, const QString &initialLower, const QString &initialUpper,
                              std::function<void(bool, const QString &)> callbackLower,
                              std::function<void(bool, const QString &)> callbackUpper) : lower_(defaultLower),
                                                                                          upper_(defaultUpper),
                                                                                          min_(min),
                                                                                          max_(max),
                                                                                          validator_(pattern),
                                                                                          label_(new QLabel(text)),
                                                                                          lowerEdit_(new QLineEdit),
                                                                                          upperEdit_(new QLineEdit),
                                                                                          callbackLower_(
                                                                                              std::move(callbackLower)),
                                                                                          callbackUpper_(
                                                                                              std::move(
                                                                                                  callbackUpper)) {
        const QString placeholder = QStringLiteral("[%1, %2]").arg(initialMin, initialMax);

        lowerEdit_->setValidator(&validator_);
        lowerEdit_->setPlaceholderText(placeholder);
        lowerEdit_->setText(initialLower);

        upperEdit_->setValidator(&validator_);
        upperEdit_->setPlaceholderText(placeholder);
        upperEdit_->setText(initialUpper);

        connLower_ = QObject::connect(lowerEdit_, &QLineEdit::editingFinished, lowerEdit_, [this] {
            const QString input = lowerEdit_->text();
            if (input == toString(lower_)) { return; }
            bool ok;
            const T v = fromString(input, ok);
            if (!ok) { refreshLowerEdit(); }
            ok = ok && setLower(v);
            callbackLower_(ok, toString(lower_));
        });

        connUpper_ = QObject::connect(upperEdit_, &QLineEdit::editingFinished, upperEdit_, [this] {
            const QString input = upperEdit_->text();
            if (input == toString(upper_)) { return; }
            bool ok;
            const T v = fromString(input, ok);
            if (!ok) { refreshUpperEdit(); }
            ok = ok && setUpper(v);
            callbackUpper_(ok, toString(upper_));
        });
    }

    virtual ~RangeForLineEdit() {
        QObject::disconnect(connLower_);
        QObject::disconnect(connUpper_);
        delete label_;
        delete lowerEdit_;
        delete upperEdit_;
    }

    // lower() == upper() 时表示范围自适应（由数据决定），消费方据此分支处理。
    // 具体等于什么值不重要，只要相等即触发自适应语义。
    [[nodiscard]] bool isAutoRange() const { return lower_ == upper_; }

    [[nodiscard]] T lower() const { return lower_; }
    [[nodiscard]] T upper() const { return upper_; }
    [[nodiscard]] T rangeMin() const { return min_; }
    [[nodiscard]] T rangeMax() const { return max_; }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QLineEdit *lowerEdit() const { return lowerEdit_; }
    [[nodiscard]] QLineEdit *upperEdit() const { return upperEdit_; }

    bool setLower(const T &v) {
        if (v < min_ || v > max_ || v > upper_) { return false; }
        lower_ = v;
        refreshLowerEdit();
        return true;
    }

    bool setUpper(const T &v) {
        if (v < min_ || v > max_ || v < lower_) { return false; }
        upper_ = v;
        refreshUpperEdit();
        return true;
    }

private:
    virtual T fromString(const QString &str, bool &ok) const = 0;

    [[nodiscard]] virtual QString toString(const T &v) const = 0;

    void refreshLowerEdit() const {
        if (!lowerEdit_) { return; }
        QSignalBlocker b(lowerEdit_);
        lowerEdit_->setText(toString(lower_));
    }

    void refreshUpperEdit() const {
        if (!upperEdit_) { return; }
        QSignalBlocker b(upperEdit_);
        upperEdit_->setText(toString(upper_));
    }

    T lower_, upper_, min_, max_;
    QRegularExpressionValidator validator_;
    QPointer<QLabel> label_;
    QPointer<QLineEdit> lowerEdit_, upperEdit_;
    QMetaObject::Connection connLower_, connUpper_;
    std::function<void(bool, const QString &)> callbackLower_, callbackUpper_;
};


// ------------------------------------------------------------
// IntRangeForLineEdit —— int 具体化
// ------------------------------------------------------------
class IntRangeForLineEdit final : public RangeForLineEdit<int> {
public:
    // 固定范围：初始显示 [defaultLower, defaultUpper]
    explicit IntRangeForLineEdit(const QString &text, const int defaultLower, const int defaultUpper, const int min,
                                 const int max, std::function<void(bool, const QString &)> callbackLower,
                                 std::function<void(bool, const QString &)> callbackUpper) : RangeForLineEdit(
        text, defaultLower, defaultUpper, min, max,
        QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,10}$") : QStringLiteral("^\\d{0,10}$")), toString(min),
        toString(max), toString(defaultLower), toString(defaultUpper), std::move(callbackLower),
        std::move(callbackUpper)) {}

    // 自适应范围：初始 lower == upper，isAutoRange() == true
    explicit IntRangeForLineEdit(const QString &text, const int min, const int max,
                                 std::function<void(bool, const QString &)> callbackLower,
                                 std::function<void(bool, const QString &)> callbackUpper) : IntRangeForLineEdit(
        text, min, min, min, max, std::move(callbackLower), std::move(callbackUpper)) {}

private:
    int fromString(const QString &str, bool &ok) const override { return str.toInt(&ok); }
    [[nodiscard]] QString toString(const int &v) const override { return QString::number(v); }
};


// ------------------------------------------------------------
// Int64RangeForLineEdit —— qint64 具体化
// ------------------------------------------------------------
class Int64RangeForLineEdit final : public RangeForLineEdit<qint64> {
public:
    // 固定范围：初始显示 [defaultLower, defaultUpper]
    explicit Int64RangeForLineEdit(const QString &text, const qint64 defaultLower, const qint64 defaultUpper,
                                   const qint64 min, const qint64 max,
                                   std::function<void(bool, const QString &)> callbackLower,
                                   std::function<void(bool, const QString &)> callbackUpper) : RangeForLineEdit(
        text, defaultLower, defaultUpper, min, max,
        QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,19}$") : QStringLiteral("^\\d{0,19}$")), toString(min),
        toString(max), toString(defaultLower), toString(defaultUpper), std::move(callbackLower),
        std::move(callbackUpper)) {}

    // 自适应范围：初始 lower == upper，isAutoRange() == true
    explicit Int64RangeForLineEdit(const QString &text, const qint64 min, const qint64 max,
                                   std::function<void(bool, const QString &)> callbackLower,
                                   std::function<void(bool, const QString &)> callbackUpper) : Int64RangeForLineEdit(
        text, min, min, min, max, std::move(callbackLower), std::move(callbackUpper)) {}

private:
    qint64 fromString(const QString &str, bool &ok) const override { return str.toLongLong(&ok); }
    [[nodiscard]] QString toString(const qint64 &v) const override { return QString::number(v); }
};
