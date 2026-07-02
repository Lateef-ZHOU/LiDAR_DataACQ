#pragma once
#include <algorithm>
#include <functional>
#include <memory>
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
// 层次结构（Base + 模板基类 + 具体类，connect 收敛到 Base）：
//
//   ParamForLineEditBase : QObject          ← edit_/label_/messageCallback_/connect/纯虚槽
//     └─ ParamForLineEdit<T>                ← value_(T)/callback_(含T)/commitEdit()/T相关纯虚
//          ├─ IntParamForLineEdit
//          ├─ Int64ParamForLineEdit
//          ├─ DoubleParamForLineEdit
//          ├─ IPv4ParamForLineEdit
//          └─ MACParamForLineEdit
//
// 构造时内建 QLabel + QLineEdit（无 parent），信号一次性连接。
// UI 层通过 label() / edit() 取指针后放入布局（Qt 自动 reparent）。
// 构造函数回调参数在值变化时调用，替代原 bindTo / onChanged。
// LenientValidator 已抽出到 Params/LenientValidator.h（与 DualParamForLineEdit 共用）。
//
// editingFinished 连接采用 PMF，落在非模板 QObject 基类 ParamForLineEditBase：
// connect 指向 Base 的纯虚槽 onEditCommit，由 TBase<T> override 调 commitEdit()。
// 接收方=本对象 → ~QObject 自动断连；零捕获、无手动 disconnect。
// 具体类不再需要转发槽（旧模式每个派生类各写 onEditCommit(){commitEdit();}）。
// ============================================================

// ============================================================
// ParamForLineEditBase — 非模板 QObject 基类：持 UI 控件 + connect + 虚槽
//
// 把不依赖模板参数 T 的部分（QLabel/QLineEdit 指针、messageCallback、connect 接线）
// 收成一层 QObject 基类，使 PMF connect 的槽落在 QObject 成员上——
// 与 DeviceBase 之于 Device<H,T> 同构。
// commitEdit() 依赖 T（fromString→T / isValid(T) / callback_(T)），留在 TBase。
// ============================================================
class ParamForLineEditBase : public QObject
{
    Q_OBJECT
public:
    explicit ParamForLineEditBase(const QString &text,
                                  std::function<void(const QString &)> messageCallback,
                                  QObject *parent = nullptr)
        : QObject(parent),
          label_(new QLabel(text)),
          edit_(new QLineEdit),
          messageCallback_(std::move(messageCallback))
    {
        // 忽略 QLineEdit 自带的 ~17 字符首选宽度（否则面板按它求和、开局偏宽）：
        // 横向 Ignored → 不抬高布局首选宽，仍能撑满 / 压缩，宽度全交父布局分配。
        edit_->setSizePolicy(QSizePolicy::Ignored, edit_->sizePolicy().verticalPolicy());
        connect(edit_, &QLineEdit::editingFinished, this, &ParamForLineEditBase::onEditCommit);
    }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QLineEdit *edit() const { return edit_; }

protected:
    // editingFinished 的虚槽：TBase<T> override 调 commitEdit()。
    virtual void onEditCommit() = 0;

    QPointer<QLabel> label_;
    QPointer<QLineEdit> edit_;
    std::function<void(const QString &)> messageCallback_;
};

// ============================================================
// ParamForLineEdit<T> — 模板基类：值存储 + 提交逻辑 + T 相关算法
// ============================================================
template<typename T> class ParamForLineEdit : public ParamForLineEditBase {
public:
    // initialText / placeholder 由派生类在初始化列表中用静态方法预先计算，
    // 以规避基类构造函数内无法调用纯虚函数的限制。
    explicit ParamForLineEdit(const QString &text, T defaultValue, QValidator *validator,
                              const QString &initialText, const QString &placeholder,
                              std::function<void(bool, const T &)> callback,
                              std::function<void(const QString &)> messageCallback,
                              QObject *parent = nullptr)
        : ParamForLineEditBase(text, std::move(messageCallback), parent),
          validator_(validator),
          value_(std::move(defaultValue)),
          callback_(std::move(callback)) {
        edit_->setValidator(validator_.get()); // unique_ptr 持有（QLineEdit::setValidator 不接管所有权）
        edit_->setPlaceholderText(placeholder);
        edit_->setText(initialText);
    }

    virtual ~ParamForLineEdit() = default;

    [[nodiscard]] T value() const { return value_; }
    [[nodiscard]] QString toString() const { return toString(value_); }

    bool setValue(const T &v) {
        if (!isValid(v)) { return false; }
        value_ = v;
        refreshEdit();
        return true;
    }

protected:
    // editingFinished 的槽体：读输入 → 校验 → 通知。
    // 依赖 T（fromString→T / isValid(T) / callback_(T)），故留在 TBase 而非 Base。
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
    void onEditCommit() override { commitEdit(); }

    [[nodiscard]] virtual bool isValid(const T &t) const = 0;

    virtual T fromString(const QString &str, bool &ok) const = 0;

    [[nodiscard]] virtual QString toString(const T &t) const = 0;

    void refreshEdit() const {
        if (!edit_) { return; }
        QSignalBlocker b(edit_);
        edit_->setText(toString(value_));
    }

    std::unique_ptr<QValidator> validator_; // 拥有 validator（消除原裸 new 泄漏；与 Range 的成员持有同构）
    T value_;
    std::function<void(bool, const T &)> callback_;
};


// ------------------------------------------------------------
// IntParamForLineEdit —— int 具体化
// ------------------------------------------------------------
class IntParamForLineEdit final : public ParamForLineEdit<int> {
    Q_OBJECT public:
    static QString format(const int t) { return QString::number(t); }
    static int parse(const QString &s, bool &ok) { return s.toInt(&ok); }
    static bool validate(const int t, const int min, const int max) { return t >= min && t <= max; }
    static QString hint(const int min, const int max) { return QStringLiteral("[%1, %2]").arg(min).arg(max); }

    explicit IntParamForLineEdit(const QString &text, const int defaultValue, const int min, const int max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr) : ParamForLineEdit(
                                                                  text, std::clamp(defaultValue, min, max), // 夹取初值到 [min,max]
                                                                  new QRegularExpressionValidator(
                                                                      QRegularExpression(
                                                                          min < 0 ? QStringLiteral("^-?\\d{0,10}$") :
                                                                              QStringLiteral("^\\d{0,10}$"))),
                                                                  format(std::clamp(defaultValue, min, max)), hint(min, max),
                                                                  [this](const bool &ok, const int &v) {
                                                                      if (ok) emit valueEdited(v);
                                                                  }, std::move(messageCallback), parent),
                                                              min_(min),
                                                              max_(max) {}

    [[nodiscard]] int rangeMin() const { return min_; }
    [[nodiscard]] int rangeMax() const { return max_; }

signals:
    void valueEdited(const int &value);

private:
    int fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const int &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const int &t) const override { return validate(t, min_, max_); }

    int min_, max_;
};


// ------------------------------------------------------------
// Int64ParamForLineEdit —— qint64 具体化
// ------------------------------------------------------------
class Int64ParamForLineEdit final : public ParamForLineEdit<qint64> {
    Q_OBJECT public:
    static QString format(const qint64 t) { return QString::number(t); }
    static qint64 parse(const QString &s, bool &ok) { return s.toLongLong(&ok); }
    static bool validate(const qint64 t, const qint64 min, const qint64 max) { return t >= min && t <= max; }
    static QString hint(const qint64 min, const qint64 max) { return QStringLiteral("[%1, %2]").arg(min).arg(max); }

    explicit Int64ParamForLineEdit(const QString &text, const qint64 defaultValue, const qint64 min, const qint64 max,
                                   std::function<void(const QString &)> messageCallback = {},
                                   QObject *parent = nullptr) : ParamForLineEdit(
                                                                    text, std::clamp(defaultValue, min, max), // 夹取初值到 [min,max]
                                                                    new QRegularExpressionValidator(
                                                                        QRegularExpression(
                                                                            min < 0 ? QStringLiteral("^-?\\d{0,19}$") :
                                                                                QStringLiteral("^\\d{0,19}$"))),
                                                                    format(std::clamp(defaultValue, min, max)), hint(min, max),
                                                                    [this](const bool &ok, const qint64 &v) {
                                                                        if (ok) emit valueEdited(v);
                                                                    }, std::move(messageCallback), parent),
                                                                min_(min),
                                                                max_(max) {}

    [[nodiscard]] qint64 rangeMin() const { return min_; }
    [[nodiscard]] qint64 rangeMax() const { return max_; }

signals:
    void valueEdited(const qint64 &value);

private:
    qint64 fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const qint64 &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const qint64 &t) const override { return validate(t, min_, max_); }

    qint64 min_, max_;
};


// ------------------------------------------------------------
// DoubleParamForLineEdit —— double 具体化（小数角度等）
// ------------------------------------------------------------
class DoubleParamForLineEdit final : public ParamForLineEdit<double> {
    Q_OBJECT public:
    static QString format(const double t) { return QString::number(t, 'f', 2); }
    static double parse(const QString &s, bool &ok) { return s.toDouble(&ok); }
    static bool validate(const double t, const double min, const double max) { return t >= min && t <= max; }
    static QString hint(const double min, const double max) { return QStringLiteral("[%1, %2]").arg(min).arg(max); }

    explicit DoubleParamForLineEdit(const QString &text, const double defaultValue, const double min, const double max,
                                    std::function<void(const QString &)> messageCallback = {},
                                    QObject *parent = nullptr) : ParamForLineEdit(
                                                                     text, std::clamp(defaultValue, min, max), // 夹取初值到 [min,max]
                                                                     new QRegularExpressionValidator(
                                                                         QRegularExpression(
                                                                             min < 0 ? QStringLiteral(
                                                                                           "^-?\\d{0,6}(\\.\\d{0,4})?$") :
                                                                                 QStringLiteral("^\\d{0,6}(\\.\\d{0,4})?$"))),
                                                                     format(std::clamp(defaultValue, min, max)), hint(min, max),
                                                                     [this](const bool &ok, const double &v) {
                                                                         if (ok) emit valueEdited(v);
                                                                     }, std::move(messageCallback), parent),
                                                                 min_(min),
                                                                 max_(max) {}

    [[nodiscard]] double rangeMin() const { return min_; }
    [[nodiscard]] double rangeMax() const { return max_; }

signals:
    void valueEdited(const double &value);

private:
    double fromString(const QString &s, bool &ok) const override { return parse(s, ok); }
    [[nodiscard]] QString toString(const double &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const double &t) const override { return validate(t, min_, max_); }

    double min_, max_;
};


// ------------------------------------------------------------
// IPv4ParamForLineEdit —— T = quint32（主机字节序）
// ------------------------------------------------------------
class IPv4ParamForLineEdit final : public ParamForLineEdit<quint32> {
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
                                  QObject *parent = nullptr) : ParamForLineEdit(
                                                                   text, parse(defaultAddr),
                                                                   new QRegularExpressionValidator(
                                                                       QRegularExpression(
                                                                           QStringLiteral(
                                                                               "^(\\d{0,3}\\.){0,3}\\d{0,3}$"))),
                                                                   format(parse(defaultAddr)), hint(),
                                                                   [this](const bool &ok, const quint32 &v) {
                                                                       if (ok) emit valueEdited(v);
                                                                   }, std::move(messageCallback), parent) {}

    [[nodiscard]] quint32 toNetworkOrder() const { return qToBigEndian(value()); }

signals:
    void valueEdited(const quint32 &value);

private:
    quint32 fromString(const QString &str, bool &ok) const override { return parse(str, ok); }
    [[nodiscard]] QString toString(const quint32 &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const quint32 &t) const override { return validate(t); }
};


// ------------------------------------------------------------
// MACParamForLineEdit —— T = QByteArray（6 字节，网络顺序）
// ------------------------------------------------------------
class MACParamForLineEdit final : public ParamForLineEdit<QByteArray> {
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
                                 QObject *parent = nullptr) : ParamForLineEdit(
                                                                  text, parse(defaultMAC),
                                                                  new LenientValidator(
                                                                      QRegularExpression(
                                                                          QStringLiteral(
                                                                              "^[0-9A-Fa-f]{2}([:\\-][0-9A-Fa-f]{2}){5}$"))),
                                                                  format(parse(defaultMAC)), hint(),
                                                                  [this](const bool &ok, const QByteArray &v) {
                                                                      if (ok) emit valueEdited(v);
                                                                  }, std::move(messageCallback), parent) {}

signals:
    void valueEdited(const QByteArray &value);

private:
    QByteArray fromString(const QString &str, bool &ok) const override { return parse(str, ok); }
    [[nodiscard]] QString toString(const QByteArray &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const QByteArray &t) const override { return validate(t); }
};
