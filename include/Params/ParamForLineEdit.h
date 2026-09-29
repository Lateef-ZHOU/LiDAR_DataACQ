#pragma once
#include <algorithm>
#include <functional>
#include <memory>
#include <QByteArray>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QWidget>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QValidator>
#include "Device/DeviceBase/PcapProtocol.h" // MAC / IPv4 值对象（网络字面量词汇的唯一实现点——本文件两个网络控件全转委托）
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
// LenientValidator 已抽出到 Params/LenientValidator.h（原与 DualParamForLineEdit 共用，后者 2026-09-29 删除）。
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
    // ── QML 皮（契约见 qml/common/ParamRow.qml 头注：kind / label / names / texts / hints + commit）──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(QStringList names READ names CONSTANT)
    Q_PROPERTY(QStringList texts READ texts NOTIFY skinChanged)
    Q_PROPERTY(QStringList hints READ hints CONSTANT)
public:
    explicit ParamForLineEditBase(const QString &text,
                                  std::function<void(const QString &)> messageCallback,
                                  QObject *parent = nullptr)
        : QObject(parent),
          labelText_(text),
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
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**2026-09-22 工厂已随迁 QML 删除**（摆放归 qml/ParamRow.qml），这一族口遂全仓无人调用；
    // **控件本身还不能删**——下拉 / 勾选 / 滑块三族的值就存在控件里，那是改造不是清理。
    [[nodiscard]] QList<QWidget *> editors() const { return {edit_}; }

    // ── QML 皮的读口（单值文本参数：一个字段，故 names 空、texts / hints 各一项）──
    [[nodiscard]] QString kind() const { return QStringLiteral("text"); }
    [[nodiscard]] QString labelText() const { return labelText_; }
    [[nodiscard]] QStringList names() const { return {}; }
    [[nodiscard]] QStringList hints() const { return {hint_}; }
    [[nodiscard]] virtual QStringList texts() const = 0;
    // QML 的输入框编辑完一次就调这个（field 恒 0）。**无论成败都会回一个 skinChanged**——
    // 值没变就不通知的话，界面上那串坏输入会赖着不走。绑定的世界里，"没变"也得说出来。
    Q_INVOKABLE virtual void commit(int field, const QString &input) = 0;

signals:
    void skinChanged(); // 皮上该显示的东西变了（QML 侧全部可变属性的 NOTIFY）

protected:
    // editingFinished 的虚槽：TBase<T> override 调 commitEdit()。
    virtual void onEditCommit() = 0;

    QString labelText_;
    QString hint_; // 占位提示（TBase 的 ctor 体里填——它才知道 placeholder）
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
        hint_ = placeholder; // QML 皮读这一份（Base 不知道 placeholder，只能由此处回填）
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

    [[nodiscard]] QStringList texts() const override { return {toString(value_)}; }
    void commit(const int, const QString &input) override { commitFrom(input); }

protected:
    // 提交一次输入：校验 → 通知。依赖 T（fromString→T / isValid(T) / callback_(T)），故留在 TBase 而非 Base。
    // **输入从形参来，不从控件读**——这样 QWidget 与 QML 两张皮共用同一个值内核。
    void commitFrom(const QString &input) {
        if (input != toString())
        {
            bool ok;
            const T result = fromString(input, ok);
            ok = ok && setValue(result);
            if (!ok) { refreshEdit(); }
            if (callback_) { callback_(ok, value_); }
            if (messageCallback_) {
                messageCallback_(
                    ok ? labelText_ + "：" + toString() : labelText_ + " 无效设置");
            }
        }
        emit skinChanged(); // 一律发（理由见 Base 的 commit 注）
    }

private:
    void onEditCommit() override { commitFrom(edit_ ? edit_->text() : QString()); }

    [[nodiscard]] virtual bool isValid(const T &t) const = 0;

    virtual T fromString(const QString &str, bool &ok) const = 0;

    [[nodiscard]] virtual QString toString(const T &t) const = 0;

    void refreshEdit() {
        if (edit_) {
            QSignalBlocker b(edit_);
            edit_->setText(toString(value_));
        }
        emit skinChanged();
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
// IPv4ParamForLineEdit —— T = IPv4（值对象，解析/格式化全委托 PcapProtocol.h 的唯一实现点；
// 原本地 parse/format/validate 与 formatIPv4 的双版本随之消亡，toNetworkOrder 零消费者已删）
// ------------------------------------------------------------
class IPv4ParamForLineEdit final : public ParamForLineEdit<IPv4> {
    Q_OBJECT public:
    static IPv4 parse(const QString &str, bool &ok) { return IPv4::fromString(str, ok); }
    // 配置默认值专用（AppConfig 书写形常量）：值对象不设忽略 ok 的通道（用户裁——倒逼调用方
    // 自带政策），本控件的政策 = 坏常量即编程错误，断言修配置；用户输入走两参版（commitEdit）。
    static IPv4 parse(const QString &str)
    {
        bool ok = false;
        const IPv4 v = IPv4::fromString(str, ok);
        Q_ASSERT(ok);
        return v;
    }
    static QString format(const IPv4 &t) { return t.toString(); }
    static QString hint() { return QStringLiteral("A.B.C.D"); }

    // 原生类型构造（主）：默认值直接给 IPv4 值对象。
    explicit IPv4ParamForLineEdit(const QString &text, std::function<void(const QString &)> messageCallback = {},
                                  IPv4 defaultAddr = {}, QObject *parent = nullptr)
        : ParamForLineEdit(text, defaultAddr,
                           new QRegularExpressionValidator(
                               QRegularExpression(QStringLiteral("^(\\d{0,3}\\.){0,3}\\d{0,3}$"))),
                           format(defaultAddr), hint(),
                           [this](const bool &ok, const IPv4 &v) { if (ok) emit valueEdited(v); },
                           std::move(messageCallback), parent) {}

    // 字符串便利构造：静态 parse 转 IPv4 后**转发**到原生构造（书写形式 → 原生值，只解析一次）。
    IPv4ParamForLineEdit(const QString &text, std::function<void(const QString &)> messageCallback,
                         const QString &defaultAddr, QObject *parent = nullptr)
        : IPv4ParamForLineEdit(text, std::move(messageCallback), parse(defaultAddr), parent) {}

signals:
    void valueEdited(const IPv4 &value);

private:
    IPv4 fromString(const QString &str, bool &ok) const override { return parse(str, ok); }
    [[nodiscard]] QString toString(const IPv4 &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const IPv4 &) const override { return true; } // 类型即有效
};


// ------------------------------------------------------------
// MACParamForLineEdit —— T = MAC（值对象，恒 6 字节为构造期不变量——原 validate(size==6)
// 与 format 的长度特判随类型保证消亡；解析/格式化全委托 PcapProtocol.h 的唯一实现点）
// ------------------------------------------------------------
class MACParamForLineEdit final : public ParamForLineEdit<MAC> {
    Q_OBJECT public:
    static MAC parse(const QString &str, bool &ok) { return MAC::fromString(str, ok); }
    // 配置默认值专用（政策同 IPv4ParamForLineEdit::parse：坏常量断言，不静默传播）。
    static MAC parse(const QString &str)
    {
        bool ok = false;
        const MAC m = MAC::fromString(str, ok);
        Q_ASSERT(ok);
        return m;
    }
    static QString format(const MAC &t) { return t.toString(); }
    static QString hint() { return QStringLiteral("AA-BB-CC-DD-EE-FF"); }

    // 原生类型构造（主）：默认值直接给 MAC 值对象（全零 = 未配置占位）。
    explicit MACParamForLineEdit(const QString &text, std::function<void(const QString &)> messageCallback = {},
                                 MAC defaultMAC = {}, QObject *parent = nullptr)
        : ParamForLineEdit(text, defaultMAC,
                           new LenientValidator(
                               QRegularExpression(QStringLiteral("^[0-9A-Fa-f]{2}([:\\-][0-9A-Fa-f]{2}){5}$"))),
                           format(defaultMAC), hint(),
                           [this](const bool &ok, const MAC &v) { if (ok) emit valueEdited(v); },
                           std::move(messageCallback), parent) {}

    // 字符串便利构造：静态 parse 转 MAC 后**转发**到原生构造。
    MACParamForLineEdit(const QString &text, std::function<void(const QString &)> messageCallback,
                        const QString &defaultMAC, QObject *parent = nullptr)
        : MACParamForLineEdit(text, std::move(messageCallback), parse(defaultMAC), parent) {}

signals:
    void valueEdited(const MAC &value);

private:
    MAC fromString(const QString &str, bool &ok) const override { return parse(str, ok); }
    [[nodiscard]] QString toString(const MAC &t) const override { return format(t); }
    [[nodiscard]] bool isValid(const MAC &) const override { return true; } // 类型即有效（全零占位亦合法）
};
