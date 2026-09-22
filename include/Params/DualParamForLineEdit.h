#pragma once
#include <algorithm>
#include <functional>
#include <memory>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QWidget>
#include <QObject>
#include <QPointer>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QString>
#include <QValidator>
#include "Params/LenientValidator.h"

// ============================================================
// 双值 LineEdit 参数对象（全部定义于本文件）
//
// 层次结构（Base + 模板基类 + 具体类，connect 收敛到 Base）：
//
//   DualParamForLineEditBase : QObject    ← label_/两个edit_/connect/两个纯虚槽
//     └─ DualParamForLineEdit<T>          ← first_/second_(T)/commitFirst/Second/T相关纯虚
//          ├─ DualIntParamForLineEdit
//          └─ DualDoubleParamForLineEdit
//
// 一个 QLabel + 两个互相独立的 QLineEdit。两个值各有自己的 默认值 / 范围 / 校验 /
// 占位提示 / 回调，互不约束——区别于 RangeForLineEdit 的 lower≤upper 范围语义。
// editingFinished 连接落在非模板 QObject 基类，具体类不再写转发槽。
// ============================================================

// ============================================================
// DualParamForLineEditBase — 非模板 QObject 基类：持 UI 控件 + connect + 虚槽
// ============================================================
class DualParamForLineEditBase : public QObject
{
    Q_OBJECT
    // ── QML 皮（契约见 qml/common/ParamRow.qml 头注）：两个字段，names 给两个小名 ──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(QStringList names READ names CONSTANT)
    Q_PROPERTY(QStringList texts READ texts NOTIFY skinChanged)
    Q_PROPERTY(QStringList hints READ hints CONSTANT)
public:
    explicit DualParamForLineEditBase(const QString &text,
                                      const QString &firstText, const QString &secondText,
                                      std::function<void(const QString &)> messageCallback,
                                      QObject *parent = nullptr)
        : QObject(parent),
          labelText_(text), firstText_(firstText), secondText_(secondText),
          label_(new QLabel(text)), firstEdit_(new QLineEdit), secondEdit_(new QLineEdit),
          messageCallback_(std::move(messageCallback)) {
        firstEdit_->setSizePolicy(QSizePolicy::Ignored, firstEdit_->sizePolicy().verticalPolicy());
        secondEdit_->setSizePolicy(QSizePolicy::Ignored, secondEdit_->sizePolicy().verticalPolicy());
        connect(firstEdit_, &QLineEdit::editingFinished, this, &DualParamForLineEditBase::onFirstCommit);
        connect(secondEdit_, &QLineEdit::editingFinished, this, &DualParamForLineEditBase::onSecondCommit);
    }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QLineEdit *firstEdit() const { return firstEdit_; }
    [[nodiscard]] QLineEdit *secondEdit() const { return secondEdit_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**2026-09-22 工厂已随迁 QML 删除**（摆放归 qml/ParamRow.qml），这一族口遂全仓无人调用；
    // **控件本身还不能删**——下拉 / 勾选 / 滑块三族的值就存在控件里，那是改造不是清理。
    [[nodiscard]] QList<QWidget *> editors() const { return {firstEdit_, secondEdit_}; }

    // ── QML 皮的读口 ──
    [[nodiscard]] QString kind() const { return QStringLiteral("text"); }
    [[nodiscard]] QString labelText() const { return labelText_; }
    [[nodiscard]] QStringList names() const { return {firstText_, secondText_}; }
    [[nodiscard]] QStringList hints() const { return {firstHint_, secondHint_}; }
    [[nodiscard]] virtual QStringList texts() const = 0;
    // field = 0 首值 / 1 次值。无论成败都会回一个 skinChanged（理由见 ParamForLineEdit.h）。
    Q_INVOKABLE virtual void commit(int field, const QString &input) = 0;

signals:
    void skinChanged();

protected:
    virtual void onFirstCommit() = 0;
    virtual void onSecondCommit() = 0;

    QString labelText_;
    QString firstText_, secondText_;
    QString firstHint_, secondHint_; // 占位提示（TBase 的 ctor 体里填）
    QPointer<QLabel> label_;
    QPointer<QLineEdit> firstEdit_, secondEdit_;
    std::function<void(const QString &)> messageCallback_;
};

// ============================================================
// DualParamForLineEdit<T> — 模板基类：双值存储 + 提交逻辑 + T 相关算法
// ============================================================
template<typename T> class DualParamForLineEdit : public DualParamForLineEditBase {
public:
    explicit DualParamForLineEdit(const QString &text,
                                  const QString &firstText, T firstDefault, QValidator *firstValidator,
                                  const QString &firstInitial, const QString &firstPlaceholder,
                                  std::function<void(bool, const T &)> firstCallback,
                                  const QString &secondText, T secondDefault, QValidator *secondValidator,
                                  const QString &secondInitial, const QString &secondPlaceholder,
                                  std::function<void(bool, const T &)> secondCallback,
                                  std::function<void(const QString &)> messageCallback,
                                  QObject *parent = nullptr)
        : DualParamForLineEditBase(text, firstText, secondText, std::move(messageCallback), parent),
          firstValidator_(firstValidator), secondValidator_(secondValidator),
          first_(std::move(firstDefault)), second_(std::move(secondDefault)),
          firstCallback_(std::move(firstCallback)), secondCallback_(std::move(secondCallback)) {
        firstHint_ = firstPlaceholder; // QML 皮读这一份
        secondHint_ = secondPlaceholder;
        firstEdit_->setValidator(firstValidator_.get()); // unique_ptr 持有（setValidator 不接管）
        firstEdit_->setPlaceholderText(firstPlaceholder);
        firstEdit_->setText(firstInitial);
        secondEdit_->setValidator(secondValidator_.get());
        secondEdit_->setPlaceholderText(secondPlaceholder);
        secondEdit_->setText(secondInitial);
    }

    virtual ~DualParamForLineEdit() = default;

    [[nodiscard]] T first() const { return first_; }
    [[nodiscard]] T second() const { return second_; }

    bool setFirst(const T &v) {
        if (!isValidFirst(v)) { return false; }
        first_ = v;
        refreshFirst();
        return true;
    }
    bool setSecond(const T &v) {
        if (!isValidSecond(v)) { return false; }
        second_ = v;
        refreshSecond();
        return true;
    }

    [[nodiscard]] QStringList texts() const override { return {toString(first_), toString(second_)}; }
    void commit(const int field, const QString &input) override
    {
        if (field == 0) commitFirst(input); else commitSecond(input);
    }

protected:
    // 提交一次输入（依赖 T，故在 TBase）。输入从形参来、不从控件读——两张皮共用同一个值内核。
    void commitFirst(const QString &input) {
        if (input != toString(first_))
        {
            bool ok;
            const T result = fromString(input, ok);
            ok = ok && setFirst(result);
            if (!ok) { refreshFirst(); }
            if (firstCallback_) { firstCallback_(ok, first_); }
            if (messageCallback_) {
                messageCallback_(ok ? firstText_ + "：" + toString(first_) : firstText_ + " 无效设置");
            }
        }
        emit skinChanged();
    }

    void commitSecond(const QString &input) {
        if (input != toString(second_))
        {
            bool ok;
            const T result = fromString(input, ok);
            ok = ok && setSecond(result);
            if (!ok) { refreshSecond(); }
            if (secondCallback_) { secondCallback_(ok, second_); }
            if (messageCallback_) {
                messageCallback_(ok ? secondText_ + "：" + toString(second_) : secondText_ + " 无效设置");
            }
        }
        emit skinChanged();
    }

private:
    void onFirstCommit() override { commitFirst(firstEdit_ ? firstEdit_->text() : QString()); }
    void onSecondCommit() override { commitSecond(secondEdit_ ? secondEdit_->text() : QString()); }

    [[nodiscard]] virtual bool isValidFirst(const T &t) const = 0;
    [[nodiscard]] virtual bool isValidSecond(const T &t) const = 0;

    virtual T fromString(const QString &str, bool &ok) const = 0;

    [[nodiscard]] virtual QString toString(const T &t) const = 0;

    void refreshFirst() {
        if (firstEdit_) {
            QSignalBlocker b(firstEdit_);
            firstEdit_->setText(toString(first_));
        }
        emit skinChanged();
    }
    void refreshSecond() {
        if (secondEdit_) {
            QSignalBlocker b(secondEdit_);
            secondEdit_->setText(toString(second_));
        }
        emit skinChanged();
    }

    std::unique_ptr<QValidator> firstValidator_, secondValidator_; // 拥有 validator（消除原 makeValidator(this) 的构造期 UB + 泄漏）
    T first_, second_;
    std::function<void(bool, const T &)> firstCallback_, secondCallback_;
};


// ------------------------------------------------------------
// DualIntParamForLineEdit —— int 具体化
// ------------------------------------------------------------
class DualIntParamForLineEdit final : public DualParamForLineEdit<int> {
    Q_OBJECT public:
    static QString format(const int t) { return QString::number(t); }
    static int parse(const QString &s, bool &ok) { return s.toInt(&ok); }
    static bool validate(const int t, const int min, const int max) { return t >= min && t <= max; }
    static QString hint(const QString &name, const int min, const int max) {
        return QStringLiteral("%1 [%2, %3]").arg(name).arg(min).arg(max);
    }
    // static + 不带 parent：原 `, this` 在基类 mem-initializer 实参里求值，此刻 QObject
    // 基尚未构造，把 this 转成 QObject* 登记父子是 [class.cdtor]/3 的 UB。validator 的
    // 所有权改由 DualParamForLineEditBase 经 unique_ptr 持有，这里只造不挂。
    static QValidator *makeValidator(const int min) {
        return new QRegularExpressionValidator(
            QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,10}$") : QStringLiteral("^\\d{0,10}$")));
    }

    explicit DualIntParamForLineEdit(const QString &text,
                                     const QString &firstName, const int firstDefault, const int firstMin,
                                     const int firstMax,
                                     const QString &secondName, const int secondDefault, const int secondMin,
                                     const int secondMax,
                                     std::function<void(const QString &)> messageCallback = {},
                                     QObject *parent = nullptr) : DualParamForLineEdit(
                                                                      text,
                                                                      firstName, std::clamp(firstDefault, firstMin, firstMax),
                                                                      makeValidator(firstMin),
                                                                      format(std::clamp(firstDefault, firstMin, firstMax)),
                                                                      hint(firstName, firstMin, firstMax),
                                                                      [this](const bool &ok, const int &v) {
                                                                          if (ok) emit firstEdited(v);
                                                                      },
                                                                      secondName, std::clamp(secondDefault, secondMin, secondMax),
                                                                      makeValidator(secondMin),
                                                                      format(std::clamp(secondDefault, secondMin, secondMax)),
                                                                      hint(secondName, secondMin, secondMax),
                                                                      [this](const bool &ok, const int &v) {
                                                                          if (ok) emit secondEdited(v);
                                                                      },
                                                                      std::move(messageCallback), parent),
                                                                  firstMin_(firstMin), firstMax_(firstMax),
                                                                  secondMin_(secondMin), secondMax_(secondMax) {}

signals:
    void firstEdited(const int &value);
    void secondEdited(const int &value);

private:
    int fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const int &t) const override { return format(t); }
    [[nodiscard]] bool isValidFirst(const int &t) const override { return validate(t, firstMin_, firstMax_); }
    [[nodiscard]] bool isValidSecond(const int &t) const override { return validate(t, secondMin_, secondMax_); }

    int firstMin_, firstMax_, secondMin_, secondMax_;
};


// ------------------------------------------------------------
// DualDoubleParamForLineEdit —— double 具体化（方位角+高度角等）
// ------------------------------------------------------------
class DualDoubleParamForLineEdit final : public DualParamForLineEdit<double> {
    Q_OBJECT public:
    static QString format(const double t) { return QString::number(t, 'f', 2); }
    static double parse(const QString &s, bool &ok) { return s.toDouble(&ok); }
    static bool validate(const double t, const double min, const double max) { return t >= min && t <= max; }
    static QString hint(const QString &name, const double min, const double max) {
        return QStringLiteral("%1 [%2, %3]").arg(name).arg(min).arg(max);
    }
    // static + 不带 parent（理由同 DualIntParamForLineEdit::makeValidator）。
    static QValidator *makeValidator(const double min) {
        return new QRegularExpressionValidator(
            QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,6}(\\.\\d{0,4})?$")
                                       : QStringLiteral("^\\d{0,6}(\\.\\d{0,4})?$")));
    }

    explicit DualDoubleParamForLineEdit(const QString &text,
                                        const QString &firstName, const double firstDefault, const double firstMin,
                                        const double firstMax,
                                        const QString &secondName, const double secondDefault, const double secondMin,
                                        const double secondMax,
                                        std::function<void(const QString &)> messageCallback = {},
                                        QObject *parent = nullptr) : DualParamForLineEdit(
                                                                         text,
                                                                         firstName, std::clamp(firstDefault, firstMin, firstMax),
                                                                         makeValidator(firstMin),
                                                                         format(std::clamp(firstDefault, firstMin, firstMax)),
                                                                         hint(firstName, firstMin, firstMax),
                                                                         [this](const bool &ok, const double &v) {
                                                                             if (ok) emit firstEdited(v);
                                                                         },
                                                                         secondName, std::clamp(secondDefault, secondMin, secondMax),
                                                                         makeValidator(secondMin),
                                                                         format(std::clamp(secondDefault, secondMin, secondMax)),
                                                                         hint(secondName, secondMin, secondMax),
                                                                         [this](const bool &ok, const double &v) {
                                                                             if (ok) emit secondEdited(v);
                                                                         },
                                                                         std::move(messageCallback), parent),
                                                                     firstMin_(firstMin), firstMax_(firstMax),
                                                                     secondMin_(secondMin), secondMax_(secondMax) {}

signals:
    void firstEdited(const double &value);
    void secondEdited(const double &value);

private:
    double fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const double &t) const override { return format(t); }
    [[nodiscard]] bool isValidFirst(const double &t) const override { return validate(t, firstMin_, firstMax_); }
    [[nodiscard]] bool isValidSecond(const double &t) const override { return validate(t, secondMin_, secondMax_); }

    double firstMin_, firstMax_, secondMin_, secondMax_;
};
