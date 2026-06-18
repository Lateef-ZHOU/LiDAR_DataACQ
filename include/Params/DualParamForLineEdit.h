#pragma once
#include <functional>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QPointer>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QString>
#include <QValidator>
#include "Params/LenientValidator.h"

// ============================================================
// 双值 LineEdit 参数对象（全部定义于本文件，与 ParamForLineEdit 同构）
//
// 层次结构：
//
//     DualParamForLineEdit<T>
//     ├─ DualIntParamForLineEdit
//     └─ DualDoubleParamForLineEdit
//
// 一个 QLabel + 两个互相独立的 QLineEdit，把"两个相关但独立的标量"挤到一行
// （如站点标定的 方位角 + 高度角）。两个值各有自己的 默认值 / 范围 / 校验 / 占位提示 /
// 回调，互不约束——区别于 RangeForLineEdit 的 lower≤upper 范围语义。
//
// 构造参数 = ParamForLineEdit 的入参各复制一份（first/second），但 text 与
// messageCallback 两者共享（一个标签、一条状态栏）。派生类用静态方法在初始化列表
// 中预先算好 initialText / placeholder / validator，规避基类构造期不能调虚函数。
// UI 层通过 label() / firstEdit() / secondEdit() 取指针放进布局（两编辑并排成一行）。
// ============================================================

template<typename T> class DualParamForLineEdit {
public:
    explicit DualParamForLineEdit(const QString &text,
                                  const QString &firstText, T firstDefault, const QValidator *firstValidator,
                                  const QString &firstInitial, const QString &firstPlaceholder,
                                  std::function<void(bool, const T &)> firstCallback,
                                  const QString &secondText, T secondDefault, const QValidator *secondValidator,
                                  const QString &secondInitial, const QString &secondPlaceholder,
                                  std::function<void(bool, const T &)> secondCallback,
                                  std::function<void(const QString &)> messageCallback)
        : first_(std::move(firstDefault)), second_(std::move(secondDefault)),
          firstText_(firstText), secondText_(secondText),
          label_(new QLabel(text)), firstEdit_(new QLineEdit), secondEdit_(new QLineEdit),
          firstCallback_(std::move(firstCallback)), secondCallback_(std::move(secondCallback)),
          messageCallback_(std::move(messageCallback)) {
        firstEdit_->setValidator(firstValidator);
        firstEdit_->setPlaceholderText(firstPlaceholder);
        firstEdit_->setText(firstInitial);
        secondEdit_->setValidator(secondValidator);
        secondEdit_->setPlaceholderText(secondPlaceholder);
        secondEdit_->setText(secondInitial);
        // 忽略 QLineEdit 自带的 ~17 字符首选宽度（否则一行两编辑求和、开局偏宽）：
        // 横向 Ignored → 宽度全交父布局分配，仍能撑满 / 压缩（与 ParamForLineEdit 一致）。
        firstEdit_->setSizePolicy(QSizePolicy::Ignored, firstEdit_->sizePolicy().verticalPolicy());
        secondEdit_->setSizePolicy(QSizePolicy::Ignored, secondEdit_->sizePolicy().verticalPolicy());
    }

    virtual ~DualParamForLineEdit() = default;

    [[nodiscard]] T first() const { return first_; }
    [[nodiscard]] T second() const { return second_; }
    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QLineEdit *firstEdit() const { return firstEdit_; }
    [[nodiscard]] QLineEdit *secondEdit() const { return secondEdit_; }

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

protected:
    // 两个 editingFinished 槽体。派生类（QObject）各用一行转发槽以 PMF 接上：
    //   connect(firstEdit(),  &QLineEdit::editingFinished, this, &Derived::onFirstCommit);
    //   connect(secondEdit(), &QLineEdit::editingFinished, this, &Derived::onSecondCommit);
    // 接收方=派生对象自身 → ~QObject 自动断连；零捕获、无手动 disconnect。
    // 槽须声明在派生类：PMF connect 把槽的类当 QObject*，本模板基类非 QObject。
    void commitFirst() {
        const QString input = firstEdit_->text();
        if (input == toString(first_)) { return; }
        bool ok;
        const T result = fromString(input, ok);
        ok = ok && setFirst(result);
        if (!ok) { refreshFirst(); }
        if (firstCallback_) { firstCallback_(ok, first_); }
        if (messageCallback_) {
            messageCallback_(ok ? firstText_ + "：" + toString(first_) : firstText_ + " 无效设置");
        }
    }

    void commitSecond() {
        const QString input = secondEdit_->text();
        if (input == toString(second_)) { return; }
        bool ok;
        const T result = fromString(input, ok);
        ok = ok && setSecond(result);
        if (!ok) { refreshSecond(); }
        if (secondCallback_) { secondCallback_(ok, second_); }
        if (messageCallback_) {
            messageCallback_(ok ? secondText_ + "：" + toString(second_) : secondText_ + " 无效设置");
        }
    }

private:
    [[nodiscard]] virtual bool isValidFirst(const T &t) const = 0;
    [[nodiscard]] virtual bool isValidSecond(const T &t) const = 0;

    virtual T fromString(const QString &str, bool &ok) const = 0;

    [[nodiscard]] virtual QString toString(const T &t) const = 0;

    void refreshFirst() const {
        if (!firstEdit_) { return; }
        QSignalBlocker b(firstEdit_);
        firstEdit_->setText(toString(first_));
    }
    void refreshSecond() const {
        if (!secondEdit_) { return; }
        QSignalBlocker b(secondEdit_);
        secondEdit_->setText(toString(second_));
    }

    T first_, second_;
    QString firstText_, secondText_;
    QPointer<QLabel> label_;
    QPointer<QLineEdit> firstEdit_, secondEdit_;
    std::function<void(bool, const T &)> firstCallback_, secondCallback_;
    std::function<void(const QString &)> messageCallback_;
};


// ------------------------------------------------------------
// DualIntParamForLineEdit —— int 具体化
// ------------------------------------------------------------
class DualIntParamForLineEdit final : public QObject, public DualParamForLineEdit<int> {
    Q_OBJECT public:
    static QString format(const int t) { return QString::number(t); }
    static int parse(const QString &s, bool &ok) { return s.toInt(&ok); }
    static bool validate(const int t, const int min, const int max) { return t >= min && t <= max; }
    static QString hint(const QString &name, const int min, const int max) {
        return QStringLiteral("%1 [%2, %3]").arg(name).arg(min).arg(max);
    }
    QValidator *makeValidator(const int min) {
        return new QRegularExpressionValidator(
            QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,10}$") : QStringLiteral("^\\d{0,10}$")), this);
    }

    explicit DualIntParamForLineEdit(const QString &text,
                                     const QString &firstName, const int firstDefault, const int firstMin,
                                     const int firstMax,
                                     const QString &secondName, const int secondDefault, const int secondMin,
                                     const int secondMax,
                                     std::function<void(const QString &)> messageCallback = {},
                                     QObject *parent = nullptr) : QObject(parent),
                                                                  DualParamForLineEdit(
                                                                      text,
                                                                      firstName, firstDefault, makeValidator(firstMin),
                                                                      format(firstDefault),
                                                                      hint(firstName, firstMin, firstMax),
                                                                      [this](const bool &ok, const int &v) {
                                                                          if (ok) emit firstEdited(v);
                                                                      },
                                                                      secondName, secondDefault, makeValidator(secondMin),
                                                                      format(secondDefault),
                                                                      hint(secondName, secondMin, secondMax),
                                                                      [this](const bool &ok, const int &v) {
                                                                          if (ok) emit secondEdited(v);
                                                                      },
                                                                      std::move(messageCallback)),
                                                                  firstMin_(firstMin), firstMax_(firstMax),
                                                                  secondMin_(secondMin), secondMax_(secondMax) {
        QObject::connect(firstEdit(), &QLineEdit::editingFinished, this, &DualIntParamForLineEdit::onFirstCommit);
        QObject::connect(secondEdit(), &QLineEdit::editingFinished, this, &DualIntParamForLineEdit::onSecondCommit);
    }

signals:
    void firstEdited(const int &value);
    void secondEdited(const int &value);

private:
    void onFirstCommit() { commitFirst(); }
    void onSecondCommit() { commitSecond(); }

    int fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const int &t) const override { return format(t); }
    [[nodiscard]] bool isValidFirst(const int &t) const override { return validate(t, firstMin_, firstMax_); }
    [[nodiscard]] bool isValidSecond(const int &t) const override { return validate(t, secondMin_, secondMax_); }

    int firstMin_, firstMax_, secondMin_, secondMax_;
};


// ------------------------------------------------------------
// DualDoubleParamForLineEdit —— double 具体化（方位角+高度角等）
// ------------------------------------------------------------
class DualDoubleParamForLineEdit final : public QObject, public DualParamForLineEdit<double> {
    Q_OBJECT public:
    static QString format(const double t) { return QString::number(t, 'f', 2); }
    static double parse(const QString &s, bool &ok) { return s.toDouble(&ok); }
    static bool validate(const double t, const double min, const double max) { return t >= min && t <= max; }
    static QString hint(const QString &name, const double min, const double max) {
        return QStringLiteral("%1 [%2, %3]").arg(name).arg(min).arg(max);
    }
    QValidator *makeValidator(const double min) {
        return new QRegularExpressionValidator(
            QRegularExpression(min < 0 ? QStringLiteral("^-?\\d{0,6}(\\.\\d{0,4})?$")
                                       : QStringLiteral("^\\d{0,6}(\\.\\d{0,4})?$")), this);
    }

    explicit DualDoubleParamForLineEdit(const QString &text,
                                        const QString &firstName, const double firstDefault, const double firstMin,
                                        const double firstMax,
                                        const QString &secondName, const double secondDefault, const double secondMin,
                                        const double secondMax,
                                        std::function<void(const QString &)> messageCallback = {},
                                        QObject *parent = nullptr) : QObject(parent),
                                                                     DualParamForLineEdit(
                                                                         text,
                                                                         firstName, firstDefault, makeValidator(firstMin),
                                                                         format(firstDefault),
                                                                         hint(firstName, firstMin, firstMax),
                                                                         [this](const bool &ok, const double &v) {
                                                                             if (ok) emit firstEdited(v);
                                                                         },
                                                                         secondName, secondDefault, makeValidator(secondMin),
                                                                         format(secondDefault),
                                                                         hint(secondName, secondMin, secondMax),
                                                                         [this](const bool &ok, const double &v) {
                                                                             if (ok) emit secondEdited(v);
                                                                         },
                                                                         std::move(messageCallback)),
                                                                     firstMin_(firstMin), firstMax_(firstMax),
                                                                     secondMin_(secondMin), secondMax_(secondMax) {
        QObject::connect(firstEdit(), &QLineEdit::editingFinished, this, &DualDoubleParamForLineEdit::onFirstCommit);
        QObject::connect(secondEdit(), &QLineEdit::editingFinished, this, &DualDoubleParamForLineEdit::onSecondCommit);
    }

signals:
    void firstEdited(const double &value);
    void secondEdited(const double &value);

private:
    void onFirstCommit() { commitFirst(); }
    void onSecondCommit() { commitSecond(); }

    double fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const double &t) const override { return format(t); }
    [[nodiscard]] bool isValidFirst(const double &t) const override { return validate(t, firstMin_, firstMax_); }
    [[nodiscard]] bool isValidSecond(const double &t) const override { return validate(t, secondMin_, secondMax_); }

    double firstMin_, firstMax_, secondMin_, secondMax_;
};
