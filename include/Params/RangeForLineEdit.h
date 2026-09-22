#pragma once
#include <algorithm>
#include <functional>
#include <QDateTime>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QWidget>
#include <QObject>
#include <QPointer>
#include <QRegularExpressionValidator>
#include <type_traits>

// ============================================================
// 整数范围参数（全部定义于本文件）
//
// 层次结构（Base + 模板基类 + 具体类，connect 收敛到 Base）：
//
//   RangeForLineEditBase : QObject      ← label_/两个edit_/validator_/connect/两个纯虚槽
//     └─ RangeForLineEdit<T>            ← lower_/upper_/min_/max_(T)/commitLower/Upper/T相关纯虚
//          ├─ IntRangeForLineEdit
//          └─ Int64RangeForLineEdit
//
// 构造时内建 QLabel + 两个 QLineEdit（无 parent），信号一次性连接。
// editingFinished 连接落在非模板 QObject 基类，具体类不再写转发槽。
// ============================================================

// ============================================================
// RangeForLineEditBase — 非模板 QObject 基类：持 UI 控件 + connect + 虚槽
// ============================================================
class RangeForLineEditBase : public QObject
{
    Q_OBJECT
    // ── QML 皮（契约见 qml/common/ParamRow.qml 头注）：两个字段 = 下限 / 上限 ──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(QStringList names READ names CONSTANT)
    Q_PROPERTY(QStringList texts READ texts NOTIFY skinChanged)
    Q_PROPERTY(QStringList hints READ hints CONSTANT)
public:
    explicit RangeForLineEditBase(const QString &text, const QRegularExpression &pattern,
                                  const QString &placeholder,
                                  const QString &initialLower, const QString &initialUpper,
                                  std::function<void(const QString &)> messageCallback,
                                  QObject *parent = nullptr)
        : QObject(parent),
          validator_(pattern),
          labelText_(text), hint_(placeholder),
          label_(new QLabel(text)),
          lowerEdit_(new QLineEdit), upperEdit_(new QLineEdit),
          messageCallback_(std::move(messageCallback)) {
        lowerEdit_->setValidator(&validator_);
        lowerEdit_->setPlaceholderText(placeholder);
        lowerEdit_->setText(initialLower);
        upperEdit_->setValidator(&validator_);
        upperEdit_->setPlaceholderText(placeholder);
        upperEdit_->setText(initialUpper);
        connect(lowerEdit_, &QLineEdit::editingFinished, this, &RangeForLineEditBase::onLowerCommit);
        connect(upperEdit_, &QLineEdit::editingFinished, this, &RangeForLineEditBase::onUpperCommit);
    }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QLineEdit *lowerEdit() const { return lowerEdit_; }
    [[nodiscard]] QLineEdit *upperEdit() const { return upperEdit_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**2026-09-22 工厂已随迁 QML 删除**（摆放归 qml/ParamRow.qml），这一族口遂全仓无人调用；
    // **控件本身还不能删**——下拉 / 勾选 / 滑块三族的值就存在控件里，那是改造不是清理。
    [[nodiscard]] QList<QWidget *> editors() const { return {lowerEdit_, upperEdit_}; }

    // ── QML 皮的读口 ──
    [[nodiscard]] QString kind() const { return QStringLiteral("text"); }
    [[nodiscard]] QString labelText() const { return labelText_; }
    [[nodiscard]] QStringList names() const { return {QStringLiteral("下限"), QStringLiteral("上限")}; }
    [[nodiscard]] QStringList hints() const { return {hint_, hint_}; }
    [[nodiscard]] virtual QStringList texts() const = 0;
    // field = 0 下限 / 1 上限。无论成败都会回一个 skinChanged（理由见 ParamForLineEdit.h）。
    Q_INVOKABLE virtual void commit(int field, const QString &input) = 0;

signals:
    void skinChanged();

protected:
    virtual void onLowerCommit() = 0;
    virtual void onUpperCommit() = 0;

    QRegularExpressionValidator validator_;
    QString labelText_;
    QString hint_;
    QPointer<QLabel> label_;
    QPointer<QLineEdit> lowerEdit_, upperEdit_;
    std::function<void(const QString &)> messageCallback_;
};

// ============================================================
// RangeForLineEdit<T> — 模板基类：范围值存储 + 提交逻辑 + T 相关算法
// ============================================================
template<typename T> class RangeForLineEdit : public RangeForLineEditBase {
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, qint64> || std::is_same_v<T, double> ||
                      std::is_same_v<T, QDateTime>,
                  "RangeForLineEdit<T>: T must be int, qint64, double or QDateTime");

public:
    explicit RangeForLineEdit(const QString &text, const T &defaultLower, const T &defaultUpper, const T &min,
                              const T &max, const QRegularExpression &pattern, const QString &initialMin,
                              const QString &initialMax, const QString &initialLower, const QString &initialUpper,
                              std::function<void(bool, const T &, const T &)> callback = {},
                              std::function<void(const QString &)> messageCallback = {},
                              QObject *parent = nullptr)
        : RangeForLineEditBase(text, pattern,
                               QStringLiteral("[%1, %2]").arg(initialMin, initialMax),
                               initialLower, initialUpper, std::move(messageCallback), parent),
          // 收敛夹取（同 RangeSlider）：越界/倒挂的初值一律夹回合法区间，杜绝 setLower/setUpper
          // 互锁的卡死非法态。成员按声明序 min_→max_→lower_→upper_ 初始化，故引用链合法。
          min_(min), max_(std::max(min, max)),
          lower_(std::clamp(defaultLower, min_, max_)),
          upper_(std::clamp(defaultUpper, lower_, max_)),
          callback_(std::move(callback)) {}

    virtual ~RangeForLineEdit() = default;

    // lower() == upper() 时表示范围自适应（由数据决定），消费方据此分支处理。
    [[nodiscard]] bool isAutoRange() const { return lower_ == upper_; }

    [[nodiscard]] T lower() const { return lower_; }
    [[nodiscard]] T upper() const { return upper_; }
    [[nodiscard]] T rangeMin() const { return min_; }
    [[nodiscard]] T rangeMax() const { return max_; }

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
    // 把两个 edit 的显示同步到（可能被 ctor 夹过的）当前值。虚函数 toString 只有在最派生类构造
    // 完成后才可安全调用，故本方法由各叶子 ctor 体调用（在模板 ctor 里调 = 纯虚调用，UB）。
    void syncEditsToValues() {
        refreshLowerEdit();
        refreshUpperEdit();
    }

    // 提交一次输入（依赖 T，故在 TBase）。输入从形参来、不从控件读——两张皮共用同一个值内核。
    void commitLower(const QString &input) {
        if (input != toString(lower_))
        {
            bool ok;
            const T v = fromString(input, ok);
            ok = ok && setLower(v);
            if (!ok) { refreshLowerEdit(); }
            if (callback_) { callback_(ok, lower_, upper_); }
            if (messageCallback_) {
                messageCallback_(ok ? labelText_ + " 下限：" + toString(lower_)
                                    : labelText_ + " 下限 无效设置");
            }
        }
        emit skinChanged();
    }

    void commitUpper(const QString &input) {
        if (input != toString(upper_))
        {
            bool ok;
            const T v = fromString(input, ok);
            ok = ok && setUpper(v);
            if (!ok) { refreshUpperEdit(); }
            if (callback_) { callback_(ok, lower_, upper_); }
            if (messageCallback_) {
                messageCallback_(ok ? labelText_ + " 上限：" + toString(upper_)
                                    : labelText_ + " 上限 无效设置");
            }
        }
        emit skinChanged();
    }

public:
    [[nodiscard]] QStringList texts() const override { return {toString(lower_), toString(upper_)}; }
    void commit(const int field, const QString &input) override
    {
        if (field == 0) commitLower(input); else commitUpper(input);
    }

private:
    void onLowerCommit() override { commitLower(lowerEdit_ ? lowerEdit_->text() : QString()); }
    void onUpperCommit() override { commitUpper(upperEdit_ ? upperEdit_->text() : QString()); }

    virtual T fromString(const QString &str, bool &ok) const = 0;

    [[nodiscard]] virtual QString toString(const T &v) const = 0;

    void refreshLowerEdit() {
        if (lowerEdit_) {
            QSignalBlocker b(lowerEdit_);
            lowerEdit_->setText(toString(lower_));
        }
        emit skinChanged();
    }

    void refreshUpperEdit() {
        if (upperEdit_) {
            QSignalBlocker b(upperEdit_);
            upperEdit_->setText(toString(upper_));
        }
        emit skinChanged();
    }

    T min_, max_, lower_, upper_; // 声明序即初始化序：min_/max_ 先定，lower_/upper_ 的夹取才能引用之
    std::function<void(bool, const T &, const T &)> callback_;
};


// ------------------------------------------------------------
// IntRangeForLineEdit —— int 具体化
// ------------------------------------------------------------
class IntRangeForLineEdit final : public RangeForLineEdit<int> {
    Q_OBJECT
public:
    // 固定范围：初始显示 [defaultLower, defaultUpper]
    explicit IntRangeForLineEdit(const QString &text, const int defaultLower, const int defaultUpper, const int min,
                                 const int max, std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr) : RangeForLineEdit<int>(
        text, defaultLower, defaultUpper, min, max,
        QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,10}$") : QStringLiteral("^\\d{0,10}$")), toString(min),
        toString(max), toString(defaultLower), toString(defaultUpper),
        [this](const bool &ok, const int &l, const int &u) { if (ok) emit rangeEdited(l, u); }, std::move(messageCallback), parent) { syncEditsToValues(); }

    // 自适应范围：初始 lower == upper，isAutoRange() == true
    explicit IntRangeForLineEdit(const QString &text, const int min, const int max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr) : IntRangeForLineEdit(
        text, min, min, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const int &lower, const int &upper);

private:
    int fromString(const QString &str, bool &ok) const override { return str.toInt(&ok); }
    [[nodiscard]] QString toString(const int &v) const override { return QString::number(v); }
};


// ------------------------------------------------------------
// DoubleRangeForLineEdit —— double 具体化（两位小数；如云台垂直扇扫的上下界）
// ------------------------------------------------------------
class DoubleRangeForLineEdit final : public RangeForLineEdit<double> {
    Q_OBJECT
public:
    explicit DoubleRangeForLineEdit(const QString &text, const double defaultLower, const double defaultUpper,
                                    const double min, const double max,
                                    std::function<void(const QString &)> messageCallback = {},
                                    QObject *parent = nullptr) : RangeForLineEdit<double>(
        text, defaultLower, defaultUpper, min, max,
        QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,6}(\\.\\d{0,4})?$") : QStringLiteral("^\\d{0,6}(\\.\\d{0,4})?$")),
        format(min), format(max), format(defaultLower), format(defaultUpper),
        [this](const bool &ok, const double &l, const double &u) { if (ok) emit rangeEdited(l, u); },
        std::move(messageCallback), parent) { syncEditsToValues(); }

signals:
    void rangeEdited(const double &lower, const double &upper);

private:
    [[nodiscard]] static QString format(const double v) { return QString::number(v, 'f', 2); }
    double fromString(const QString &str, bool &ok) const override { return str.toDouble(&ok); }
    [[nodiscard]] QString toString(const double &v) const override { return format(v); }
};


// ------------------------------------------------------------
// Int64RangeForLineEdit —— qint64 具体化
// ------------------------------------------------------------
class Int64RangeForLineEdit final : public RangeForLineEdit<qint64> {
    Q_OBJECT
public:
    // 固定范围：初始显示 [defaultLower, defaultUpper]
    explicit Int64RangeForLineEdit(const QString &text, const qint64 defaultLower, const qint64 defaultUpper,
                                   const qint64 min, const qint64 max,
                                   std::function<void(const QString &)> messageCallback = {},
                                   QObject *parent = nullptr) : RangeForLineEdit(
        text, defaultLower, defaultUpper, min, max,
        QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,19}$") : QStringLiteral("^\\d{0,19}$")), toString(min),
        toString(max), toString(defaultLower), toString(defaultUpper),
        [this](const bool &ok, const qint64 &l, const qint64 &u) { if (ok) emit rangeEdited(l, u); }, std::move(messageCallback), parent) { syncEditsToValues(); }

    // 自适应范围：初始 lower == upper，isAutoRange() == true
    explicit Int64RangeForLineEdit(const QString &text, const qint64 min, const qint64 max,
                                   std::function<void(const QString &)> messageCallback = {},
                                   QObject *parent = nullptr) : Int64RangeForLineEdit(
        text, min, min, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const qint64 &lower, const qint64 &upper);

private:
    qint64 fromString(const QString &str, bool &ok) const override { return str.toLongLong(&ok); }
    [[nodiscard]] QString toString(const qint64 &v) const override { return QString::number(v); }
};


// ------------------------------------------------------------
// DateTimeRangeForLineEdit —— QDateTime 具体化（绝对时间区间）
//
// 备用类型：风羽图时间窗当前用「最近 N 分钟」单值滑块；待需要绝对 from/to 框选时，
// 把控件换成本类即可，无需改动模板基类。校验用宽松正则（数字/冒号/横杠/空格），真正
// 的合法性由 fromString 的 QDateTime::fromString 判定（非法即 invalid → ok=false）。
// ------------------------------------------------------------
class DateTimeRangeForLineEdit final : public RangeForLineEdit<QDateTime> {
    Q_OBJECT
public:
    static constexpr auto kFormat = "yyyy-MM-dd HH:mm:ss";
    explicit DateTimeRangeForLineEdit(const QString &text,
                                      const QDateTime &defaultLower, const QDateTime &defaultUpper,
                                      const QDateTime &min, const QDateTime &max,
                                      std::function<void(const QString &)> messageCallback = {},
                                      QObject *parent = nullptr)
        : RangeForLineEdit<QDateTime>(
              text, defaultLower, defaultUpper, min, max,
              QRegularExpression(QStringLiteral("^[0-9:\\-\\s]*$")),
              min.toString(kFormat), max.toString(kFormat),
              defaultLower.toString(kFormat), defaultUpper.toString(kFormat),
              [this](const bool &ok, const QDateTime &l, const QDateTime &u) { if (ok) emit rangeEdited(l, u); },
              std::move(messageCallback), parent) { syncEditsToValues(); }

signals:
    void rangeEdited(const QDateTime &lower, const QDateTime &upper);

private:
    QDateTime fromString(const QString &str, bool &ok) const override {
        const QDateTime dt = QDateTime::fromString(str, kFormat);
        ok = dt.isValid();
        return dt;
    }
    [[nodiscard]] QString toString(const QDateTime &v) const override { return v.toString(kFormat); }
};
