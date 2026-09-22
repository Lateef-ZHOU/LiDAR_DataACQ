#pragma once
#include <functional>
#include <QCheckBox>
#include <QLabel>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QWidget>

// ============================================================
// BoolForCheckBox —— 布尔勾选框参数
//
// 最简单的 Param 类型：无模板、无 label。
// 构造时内建 QCheckBox（无 parent），信号一次性连接。
// UI 层通过 checkBox() 取指针后放入布局。
// 勾选变化时发出 toggled 信号。
// ============================================================

class BoolForCheckBox final : public QObject {
    Q_OBJECT
    // ── QML 皮（契约见 qml/common/ParamRow.qml 头注）：布尔型，文字长在勾选框自己身上 ──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(bool checked READ value NOTIFY skinChanged)
public:
    explicit BoolForCheckBox(const QString &text, const bool defaultValue,
                             std::function<void(const QString &)> messageCallback = {},
                             QObject *parent = nullptr)
        : QObject(parent),
          checkBox_(new QCheckBox(text)),
          messageCallback_(std::move(messageCallback)) {
        checkBox_->setChecked(defaultValue);

        connect(checkBox_, &QCheckBox::toggled, this, &BoolForCheckBox::onToggled);
    }

    ~BoolForCheckBox() override = default;

    BoolForCheckBox(const BoolForCheckBox &) = delete;
    BoolForCheckBox &operator=(const BoolForCheckBox &) = delete;
    BoolForCheckBox(BoolForCheckBox &&) = delete;
    BoolForCheckBox &operator=(BoolForCheckBox &&) = delete;

    [[nodiscard]] bool value() const { return checkBox_->isChecked(); }
    [[nodiscard]] QCheckBox *checkBox() const { return checkBox_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**2026-09-22 工厂已随迁 QML 删除**（摆放归 qml/ParamRow.qml），这一族口遂全仓无人调用；
    // **控件本身还不能删**——下拉 / 勾选 / 滑块三族的值就存在控件里，那是改造不是清理。
    // **本参数没有独立提示词**——文字长在勾选框自己身上，故 label() 恒为空，工厂见空即整行铺满。
    [[nodiscard]] QLabel *label() const { return nullptr; }
    [[nodiscard]] QList<QWidget *> editors() const { return {checkBox_}; }

    // ── QML 皮的读口（勾选态仍存在 QCheckBox 里，两张皮读同一份）──
    [[nodiscard]] QString kind() const { return QStringLiteral("bool"); }
    [[nodiscard]] QString labelText() const { return checkBox_ ? checkBox_->text() : QString(); }
    Q_INVOKABLE void toggle(const bool v) { if (checkBox_) checkBox_->setChecked(v); }

    void setValue(const bool &v) const { checkBox_->setChecked(v); } // toggled → onToggled → skinChanged

signals:
    void toggled(const bool &checked);
    void skinChanged();

private:
    // toggled 槽体（PMF 接入，接收方=本对象 → ~QObject 自动断连，零捕获、无手动 disconnect）
    void onToggled(const bool checked) {
        emit toggled(checked);
        emit skinChanged();
        if (messageCallback_) {
            messageCallback_(checkBox_->text() + "：" + (checked ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
        }
    }

    QPointer<QCheckBox> checkBox_;
    std::function<void(const QString &)> messageCallback_;
};
