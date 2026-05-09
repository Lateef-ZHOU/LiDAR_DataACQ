#pragma once
#include <functional>
#include <QCheckBox>
#include <QPointer>

// ============================================================
// BoolForCheckBox —— 布尔勾选框参数
//
// 最简单的 Param 类型：无模板、无 label。
// 构造时内建 QCheckBox（无 parent），信号一次性连接。
// UI 层通过 checkBox() 取指针后放入布局。
// 构造函数回调参数在勾选变化时调用。
// ============================================================

class BoolForCheckBox {
public:
    explicit BoolForCheckBox(const QString &text, const bool defaultValue,
                             std::function<void(bool)> callback,
                             std::function<void(const QString &)> messageCallback = {})
        : checkBox_(new QCheckBox(text)),
          callback_(std::move(callback)),
          messageCallback_(std::move(messageCallback)) {
        checkBox_->setChecked(defaultValue);

        connection_ = QObject::connect(checkBox_, &QCheckBox::toggled, checkBox_, [this](const bool checked) {
            if (callback_) { callback_(checked); }
            if (messageCallback_) {
                messageCallback_(checkBox_->text() + "：" + (checked ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
            }
        });
    }

    ~BoolForCheckBox() {
        QObject::disconnect(connection_);
    }

    BoolForCheckBox(const BoolForCheckBox &) = delete;
    BoolForCheckBox &operator=(const BoolForCheckBox &) = delete;
    BoolForCheckBox(BoolForCheckBox &&) = delete;
    BoolForCheckBox &operator=(BoolForCheckBox &&) = delete;

    [[nodiscard]] bool value() const { return checkBox_->isChecked(); }
    [[nodiscard]] QCheckBox *checkBox() const { return checkBox_; }

    void setValue(const bool &v) const { checkBox_->setChecked(v); }

private:
    QPointer<QCheckBox> checkBox_;
    QMetaObject::Connection connection_;
    std::function<void(bool)> callback_;
    std::function<void(const QString &)> messageCallback_;
};
