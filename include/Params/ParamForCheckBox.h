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
    // 收敛到一处。**迁 QML 时这一族口连同工厂一起删**，值内核不动。
    // **本参数没有独立提示词**——文字长在勾选框自己身上，故 label() 恒为空，工厂见空即整行铺满。
    [[nodiscard]] QLabel *label() const { return nullptr; }
    [[nodiscard]] QList<QWidget *> editors() const { return {checkBox_}; }

    void setValue(const bool &v) const { checkBox_->setChecked(v); }

signals:
    void toggled(const bool &checked);

private:
    // toggled 槽体（PMF 接入，接收方=本对象 → ~QObject 自动断连，零捕获、无手动 disconnect）
    void onToggled(const bool checked) {
        emit toggled(checked);
        if (messageCallback_) {
            messageCallback_(checkBox_->text() + "：" + (checked ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
        }
    }

    QPointer<QCheckBox> checkBox_;
    std::function<void(const QString &)> messageCallback_;
};
