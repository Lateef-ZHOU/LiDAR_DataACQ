#pragma once
#include <functional>
#include <QByteArray>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtEndian>
#include <QValidator>
#include "Params/LenientValidator.h"

// ============================================================
// 单值 LineEdit 参数对象（全部定义于本文件）
//
// 层次结构：
//
//     ├─ IntParamForLineEdit
//     ├─ Int64ParamForLineEdit
//     ├─ IPv4ParamForLineEdit
//     └─ MACParamForLineEdit
//
// 构造时内建 QLabel + QLineEdit（无 parent），信号一次性连接。
// UI 层通过 label() / edit() 取指针后放入布局（Qt 自动 reparent）。
// 构造函数回调参数在值变化时调用，替代原 bindTo / onChanged。
// LenientValidator 已抽出到 Params/LenientValidator.h（与 DualParamForLineEdit 共用）。
//
// editingFinished 连接采用 PMF：接收方=派生参数对象自身（QObject），
// 由 ~QObject 自动断连。零捕获、无手动 disconnect、无逐站点寿命分析——
// 安全是连接形式的属性，不是纪律。槽体 commitEdit() 在基类，派生类用一行
// 转发槽 onEditCommit() 接上（详见基类 commitEdit 注释）。
// ============================================================

template<typename T> class ParamForLineEdit {
public:
    // initialText / placeholder 由派生类在初始化列表中用静态方法预先计算，
    // 以规避基类构造函数内无法调用纯虚函数的限制。
    explicit ParamForLineEdit(const QString &text, T defaultValue, const QValidator *validator,
                              const QString &initialText, const QString &placeholder,
                              std::function<void(bool, const T &)> callback,
                              std::function<void(const QString &)> messageCallback) : value_(std::move(defaultValue)),
                                                                                      label_(new QLabel(text)),
                                                                                      edit_(new QLineEdit),
                                                                                      callback_(std::move(callback)),
                                                                                      messageCallback_(
                                                                                          std::move(messageCallback)) {
        edit_->setValidator(validator);
        edit_->setPlaceholderText(placeholder);
        edit_->setText(initialText);
        // 忽略 QLineEdit 自带的 ~17 字符首选宽度（否则面板按它求和、开局偏宽）：
        // 横向 Ignored → 不抬高布局首选宽，仍能撑满 / 压缩，宽度全交父布局分配。
        edit_->setSizePolicy(QSizePolicy::Ignored, edit_->sizePolicy().verticalPolicy());
    }

    virtual ~ParamForLineEdit() = default;

    [[nodiscard]] T value() const { return value_; }
    [[nodiscard]] QString toString() const { return toString(value_); }
    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QLineEdit *edit() const { return edit_; }

    bool setValue(const T &v) {
        if (!isValid(v)) { return false; }
        value_ = v;
        refreshEdit();
        return true;
    }

protected:
    // editingFinished 的槽体。派生类（QObject）用一行转发槽以 PMF 接上：
    //   void onEditCommit() { commitEdit(); }
    //   connect(edit(), &QLineEdit::editingFinished, this, &Derived::onEditCommit);
    // 接收方=派生参数对象自身 → ~QObject 自动断连；零捕获、无手动 disconnect、无悬空可分析。
    // 槽必须声明在派生类：Qt 的 PMF connect 把槽的类当 QObject*，而本模板基类非 QObject。
    void commitEdit() {
        const QString input = edit_->text();
        if (input == toString()) { return; }
        bool ok;
        const T result = fromString(input, ok);
        ok = ok && setValue(result);
        if (!ok) { refreshEdit(); }
        if (callback_) { callback_(ok, value_); }
        if (label_ && messageCallback_) {
            messageCallback_(
                ok ? label_->text() + "：" + toString() : label_->text() + " 无效设置");
        }
    }

private:
    [[nodiscard]] virtual bool isValid(const T &t) const = 0;

    virtual T fromString(const QString &str, bool &ok) const = 0;

    [[nodiscard]] virtual QString toString(const T &t) const = 0;

    void refreshEdit() const {
        if (!edit_) { return; }
        QSignalBlocker b(edit_);
        edit_->setText(toString(value_));
    }

    T value_;
    QPointer<QLabel> label_;
    QPointer<QLineEdit> edit_;
    std::function<void(bool, const T &)> callback_;
    std::function<void(const QString &)> messageCallback_;
};


// ------------------------------------------------------------
// IntParamForLineEdit —— int 具体化
// ------------------------------------------------------------
class IntParamForLineEdit final : public QObject, public ParamForLineEdit<int> {
    Q_OBJECT public:
    static QString format(const int t) { return QString::number(t); }
    static int parse(const QString &s, bool &ok) { return s.toInt(&ok); }
    static bool validate(const int t, const int min, const int max) { return t >= min && t <= max; }
    static QString hint(const int min, const int max) { return QStringLiteral("[%1, %2]").arg(min).arg(max); }

    explicit IntParamForLineEdit(const QString &text, const int defaultValue, const int min, const int max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr) : QObject(parent),
                                                              ParamForLineEdit(
                                                                  text, defaultValue,
                                                                  new QRegularExpressionValidator(
                                                                      QRegularExpression(
                                                                          min < 0 ? QStringLiteral("^-?\\d{0,10}$") :
                                                                              QStringLiteral("^\\d{0,10}$"))),
                                                                  format(defaultValue), hint(min, max),
                                                                  [this](const bool &ok, const int &v) {
                                                                      if (ok) emit valueEdited(v);
                                                                  }, std::move(messageCallback)),
                                                              min_(min),
                                                              max_(max) {
        QObject::connect(edit(), &QLineEdit::editingFinished, this, &IntParamForLineEdit::onEditCommit);
    }

    [[nodiscard]] int rangeMin() const { return min_; }
    [[nodiscard]] int rangeMax() const { return max_; }

signals:
    void valueEdited(const int &value);

private:
    void onEditCommit() { commitEdit(); }

    int fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const int &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const int &t) const override { return validate(t, min_, max_); }

    int min_, max_;
};


// ------------------------------------------------------------
// Int64ParamForLineEdit —— qint64 具体化
// ------------------------------------------------------------
class Int64ParamForLineEdit final : public QObject, public ParamForLineEdit<qint64> {
    Q_OBJECT public:
    static QString format(const qint64 t) { return QString::number(t); }
    static qint64 parse(const QString &s, bool &ok) { return s.toLongLong(&ok); }
    static bool validate(const qint64 t, const qint64 min, const qint64 max) { return t >= min && t <= max; }
    static QString hint(const qint64 min, const qint64 max) { return QStringLiteral("[%1, %2]").arg(min).arg(max); }

    explicit Int64ParamForLineEdit(const QString &text, const qint64 defaultValue, const qint64 min, const qint64 max,
                                   std::function<void(const QString &)> messageCallback = {},
                                   QObject *parent = nullptr) : QObject(parent),
                                                                ParamForLineEdit(
                                                                    text, defaultValue,
                                                                    new QRegularExpressionValidator(
                                                                        QRegularExpression(
                                                                            min < 0 ? QStringLiteral("^-?\\d{0,19}$") :
                                                                                QStringLiteral("^\\d{0,19}$"))),
                                                                    format(defaultValue), hint(min, max),
                                                                    [this](const bool &ok, const qint64 &v) {
                                                                        if (ok) emit valueEdited(v);
                                                                    }, std::move(messageCallback)),
                                                                min_(min),
                                                                max_(max) {
        QObject::connect(edit(), &QLineEdit::editingFinished, this, &Int64ParamForLineEdit::onEditCommit);
    }

    [[nodiscard]] qint64 rangeMin() const { return min_; }
    [[nodiscard]] qint64 rangeMax() const { return max_; }

signals:
    void valueEdited(const qint64 &value);

private:
    void onEditCommit() { commitEdit(); }

    qint64 fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const qint64 &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const qint64 &t) const override { return validate(t, min_, max_); }

    qint64 min_, max_;
};


// ------------------------------------------------------------
// DoubleParamForLineEdit —— double 具体化（小数角度等）
// ------------------------------------------------------------
class DoubleParamForLineEdit final : public QObject, public ParamForLineEdit<double> {
    Q_OBJECT public:
    static QString format(const double t) { return QString::number(t, 'f', 2); }
    static double parse(const QString &s, bool &ok) { return s.toDouble(&ok); }
    static bool validate(const double t, const double min, const double max) { return t >= min && t <= max; }
    static QString hint(const double min, const double max) { return QStringLiteral("[%1, %2]").arg(min).arg(max); }

    explicit DoubleParamForLineEdit(const QString &text, const double defaultValue, const double min, const double max,
                                    std::function<void(const QString &)> messageCallback = {},
                                    QObject *parent = nullptr) : QObject(parent),
                                                                 ParamForLineEdit(
                                                                     text, defaultValue,
                                                                     new QRegularExpressionValidator(
                                                                         QRegularExpression(
                                                                             min < 0 ? QStringLiteral(
                                                                                           "^-?\\d{0,6}(\\.\\d{0,4})?$") :
                                                                                 QStringLiteral("^\\d{0,6}(\\.\\d{0,4})?$"))),
                                                                     format(defaultValue), hint(min, max),
                                                                     [this](const bool &ok, const double &v) {
                                                                         if (ok) emit valueEdited(v);
                                                                     }, std::move(messageCallback)),
                                                                 min_(min),
                                                                 max_(max) {
        QObject::connect(edit(), &QLineEdit::editingFinished, this, &DoubleParamForLineEdit::onEditCommit);
    }

    [[nodiscard]] double rangeMin() const { return min_; }
    [[nodiscard]] double rangeMax() const { return max_; }

signals:
    void valueEdited(const double &value);

private:
    void onEditCommit() { commitEdit(); }

    double fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const double &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const double &t) const override { return validate(t, min_, max_); }

    double min_, max_;
};


// ------------------------------------------------------------
// IPv4ParamForLineEdit —— T = quint32（主机字节序）
// ------------------------------------------------------------
class IPv4ParamForLineEdit final : public QObject, public ParamForLineEdit<quint32> {
    Q_OBJECT public:
    static quint32 parse(const QString &str, bool &ok) {
        const QStringList parts = str.split(QLatin1Char('.'));
        if (parts.size() != 4) {
            ok = false;
            return {};
        }
        quint32 result = 0;
        for (int i = 0; i < 4; ++i) {
            bool segOk = false;
            const uint seg = parts[i].toUInt(&segOk);
            if (!segOk || seg > 255) {
                ok = false;
                return {};
            }
            result = result << 8 | seg;
        }
        ok = true;
        return result;
    }

    static quint32 parse(const QString &str) {
        bool ok = false;
        return parse(str, ok);
    }

    static bool validate(quint32) { return true; }

    static QString format(const quint32 t) {
        return QString::asprintf("%u.%u.%u.%u", t >> 24 & 0xFF, t >> 16 & 0xFF, t >> 8 & 0xFF, t & 0xFF);
    }

    static QString hint() { return QStringLiteral("A.B.C.D"); }

    explicit IPv4ParamForLineEdit(const QString &text, std::function<void(const QString &)> messageCallback = {},
                                  const QString &defaultAddr = QStringLiteral("0.0.0.0"),
                                  QObject *parent = nullptr) : QObject(parent),
                                                               ParamForLineEdit(
                                                                   text, parse(defaultAddr),
                                                                   new QRegularExpressionValidator(
                                                                       QRegularExpression(
                                                                           QStringLiteral(
                                                                               "^(\\d{0,3}\\.){0,3}\\d{0,3}$"))),
                                                                   format(parse(defaultAddr)), hint(),
                                                                   [this](const bool &ok, const quint32 &v) {
                                                                       if (ok) emit valueEdited(v);
                                                                   }, std::move(messageCallback)) {
        QObject::connect(edit(), &QLineEdit::editingFinished, this, &IPv4ParamForLineEdit::onEditCommit);
    }

    [[nodiscard]] quint32 toNetworkOrder() const { return qToBigEndian(value()); }

signals:
    void valueEdited(const quint32 &value);

private:
    void onEditCommit() { commitEdit(); }

    quint32 fromString(const QString &str, bool &ok) const override { return parse(str, ok); }
    [[nodiscard]] QString toString(const quint32 &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const quint32 &t) const override { return validate(t); }
};


// ------------------------------------------------------------
// MACParamForLineEdit —— T = QByteArray（6 字节，网络顺序）
// ------------------------------------------------------------
class MACParamForLineEdit final : public QObject, public ParamForLineEdit<QByteArray> {
    Q_OBJECT public:
    static QByteArray parse(const QString &str, bool &ok) {
        QString cleaned = str;
        cleaned.remove(QLatin1Char(':'));
        cleaned.remove(QLatin1Char('-'));
        if (cleaned.size() != 12) {
            ok = false;
            return {};
        }
        static const QRegularExpression hexRe(QStringLiteral("^[0-9A-Fa-f]{12}$"));
        if (!hexRe.match(cleaned).hasMatch()) {
            ok = false;
            return {};
        }
        QByteArray tmp;
        tmp.reserve(6);
        for (int i = 0; i < 12; i += 2) {
            bool byteOk = false;
            const quint8 byte = static_cast<quint8>(QStringView(cleaned).mid(i, 2).toUInt(&byteOk, 16));
            if (!byteOk) {
                ok = false;
                return {};
            }
            tmp.append(static_cast<char>(byte));
        }
        ok = true;
        return tmp;
    }

    static QByteArray parse(const QString &str) {
        bool ok = false;
        return parse(str, ok);
    }

    static bool validate(const QByteArray &t) { return t.size() == 6; }

    static QString format(const QByteArray &t) {
        if (t.size() != 6) { return QStringLiteral("00-00-00-00-00-00"); }
        return QString::asprintf("%02X-%02X-%02X-%02X-%02X-%02X", static_cast<quint8>(t[0]), static_cast<quint8>(t[1]),
                                 static_cast<quint8>(t[2]), static_cast<quint8>(t[3]), static_cast<quint8>(t[4]),
                                 static_cast<quint8>(t[5]));
    }

    static QString hint() { return QStringLiteral("AA-BB-CC-DD-EE-FF"); }

    explicit MACParamForLineEdit(const QString &text, std::function<void(const QString &)> messageCallback = {},
                                 const QString &defaultMAC = QStringLiteral("00-00-00-00-00-00"),
                                 QObject *parent = nullptr) : QObject(parent),
                                                              ParamForLineEdit(
                                                                  text, parse(defaultMAC),
                                                                  new LenientValidator(
                                                                      QRegularExpression(
                                                                          QStringLiteral(
                                                                              "^[0-9A-Fa-f]{2}([:\\-][0-9A-Fa-f]{2}){5}$"))),
                                                                  format(parse(defaultMAC)), hint(),
                                                                  [this](const bool &ok, const QByteArray &v) {
                                                                      if (ok) emit valueEdited(v);
                                                                  }, std::move(messageCallback)) {
        QObject::connect(edit(), &QLineEdit::editingFinished, this, &MACParamForLineEdit::onEditCommit);
    }

signals:
    void valueEdited(const QByteArray &value);

private:
    void onEditCommit() { commitEdit(); }

    QByteArray fromString(const QString &str, bool &ok) const override { return parse(str, ok); }
    [[nodiscard]] QString toString(const QByteArray &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const QByteArray &t) const override { return validate(t); }
};
