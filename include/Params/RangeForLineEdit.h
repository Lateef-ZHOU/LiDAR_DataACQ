#pragma once
#include <functional>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QPointer>
#include <QRegularExpressionValidator>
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
// 构造函数中传入 callback(ok, lower, upper)，替代原 onLowerChanged / onUpperChanged。
// ============================================================

template<typename T> class RangeForLineEdit {
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, qint64>, "RangeForLineEdit<T>: T must be int or qint64");

public:
    // initialLower / initialUpper 由派生类在初始化列表中预先计算，
    // 以规避基类构造函数内无法调用纯虚函数的限制。
    explicit RangeForLineEdit(const QString &text, const T &defaultLower, const T &defaultUpper, const T &min,
                              const T &max, const QRegularExpression &pattern, const QString &initialMin,
                              const QString &initialMax, const QString &initialLower, const QString &initialUpper,
                              std::function<void(bool, const T &, const T &)> callback = {},
                              std::function<void(const QString &)> messageCallback = {})
        : lower_(defaultLower), upper_(defaultUpper),
          min_(min), max_(max), validator_(pattern),
          label_(new QLabel(text)),
          lowerEdit_(new QLineEdit), upperEdit_(new QLineEdit),
          callback_(std::move(callback)),
          messageCallback_(std::move(messageCallback)) {
        const QString placeholder = QStringLiteral("[%1, %2]").arg(initialMin, initialMax);

        lowerEdit_->setValidator(&validator_);
        lowerEdit_->setPlaceholderText(placeholder);
        lowerEdit_->setText(initialLower);

        upperEdit_->setValidator(&validator_);
        upperEdit_->setPlaceholderText(placeholder);
        upperEdit_->setText(initialUpper);
    }

    virtual ~RangeForLineEdit() = default;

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

protected:
    // 两个 editingFinished 槽体。派生类（QObject）各用一行转发槽以 PMF 接上：
    //   connect(lowerEdit(), &QLineEdit::editingFinished, this, &Derived::onLowerCommit);
    //   connect(upperEdit(), &QLineEdit::editingFinished, this, &Derived::onUpperCommit);
    // 接收方=派生对象自身 → ~QObject 自动断连；零捕获、无手动 disconnect。
    // 槽须声明在派生类：PMF connect 把槽的类当 QObject*，本模板基类非 QObject。
    void commitLower() {
        const QString input = lowerEdit_->text();
        if (input == toString(lower_)) { return; }
        bool ok;
        const T v = fromString(input, ok);
        ok = ok && setLower(v);
        if (!ok) { refreshLowerEdit(); }
        if (callback_) { callback_(ok, lower_, upper_); }
        if (label_ && messageCallback_) {
            messageCallback_(ok ? label_->text() + " 下限：" + toString(lower_)
                                : label_->text() + " 下限 无效设置");
        }
    }

    void commitUpper() {
        const QString input = upperEdit_->text();
        if (input == toString(upper_)) { return; }
        bool ok;
        const T v = fromString(input, ok);
        ok = ok && setUpper(v);
        if (!ok) { refreshUpperEdit(); }
        if (callback_) { callback_(ok, lower_, upper_); }
        if (label_ && messageCallback_) {
            messageCallback_(ok ? label_->text() + " 上限：" + toString(upper_)
                                : label_->text() + " 上限 无效设置");
        }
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
    std::function<void(bool, const T &, const T &)> callback_;
    std::function<void(const QString &)> messageCallback_;
};


// ------------------------------------------------------------
// IntRangeForLineEdit —— int 具体化
// ------------------------------------------------------------
class IntRangeForLineEdit final : public QObject, public RangeForLineEdit<int> {
    Q_OBJECT
public:
    // 固定范围：初始显示 [defaultLower, defaultUpper]
    explicit IntRangeForLineEdit(const QString &text, const int defaultLower, const int defaultUpper, const int min,
                                 const int max, std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr) : QObject(parent), RangeForLineEdit<int>(
        text, defaultLower, defaultUpper, min, max,
        QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,10}$") : QStringLiteral("^\\d{0,10}$")), toString(min),
        toString(max), toString(defaultLower), toString(defaultUpper),
        [this](const bool &ok, const int &l, const int &u) { if (ok) emit rangeEdited(l, u); }, std::move(messageCallback)) {
        QObject::connect(lowerEdit(), &QLineEdit::editingFinished, this, &IntRangeForLineEdit::onLowerCommit);
        QObject::connect(upperEdit(), &QLineEdit::editingFinished, this, &IntRangeForLineEdit::onUpperCommit);
    }

    // 自适应范围：初始 lower == upper，isAutoRange() == true
    explicit IntRangeForLineEdit(const QString &text, const int min, const int max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr) : IntRangeForLineEdit(
        text, min, min, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const int &lower, const int &upper);

private:
    void onLowerCommit() { commitLower(); }
    void onUpperCommit() { commitUpper(); }

    int fromString(const QString &str, bool &ok) const override { return str.toInt(&ok); }
    [[nodiscard]] QString toString(const int &v) const override { return QString::number(v); }
};


// ------------------------------------------------------------
// Int64RangeForLineEdit —— qint64 具体化
// ------------------------------------------------------------
class Int64RangeForLineEdit final : public QObject, public RangeForLineEdit<qint64> {
    Q_OBJECT
public:
    // 固定范围：初始显示 [defaultLower, defaultUpper]
    explicit Int64RangeForLineEdit(const QString &text, const qint64 defaultLower, const qint64 defaultUpper,
                                   const qint64 min, const qint64 max,
                                   std::function<void(const QString &)> messageCallback = {},
                                   QObject *parent = nullptr) : QObject(parent), RangeForLineEdit(
        text, defaultLower, defaultUpper, min, max,
        QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,19}$") : QStringLiteral("^\\d{0,19}$")), toString(min),
        toString(max), toString(defaultLower), toString(defaultUpper),
        [this](const bool &ok, const qint64 &l, const qint64 &u) { if (ok) emit rangeEdited(l, u); }, std::move(messageCallback)) {
        QObject::connect(lowerEdit(), &QLineEdit::editingFinished, this, &Int64RangeForLineEdit::onLowerCommit);
        QObject::connect(upperEdit(), &QLineEdit::editingFinished, this, &Int64RangeForLineEdit::onUpperCommit);
    }

    // 自适应范围：初始 lower == upper，isAutoRange() == true
    explicit Int64RangeForLineEdit(const QString &text, const qint64 min, const qint64 max,
                                   std::function<void(const QString &)> messageCallback = {},
                                   QObject *parent = nullptr) : Int64RangeForLineEdit(
        text, min, min, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const qint64 &lower, const qint64 &upper);

private:
    void onLowerCommit() { commitLower(); }
    void onUpperCommit() { commitUpper(); }

    qint64 fromString(const QString &str, bool &ok) const override { return str.toLongLong(&ok); }
    [[nodiscard]] QString toString(const qint64 &v) const override { return QString::number(v); }
};
