#pragma once
#include <functional>
#include <QCheckBox>
#include <QObject>
#include <QPointer>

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

        connection_ = QObject::connect(checkBox_, &QCheckBox::toggled, checkBox_, [this](const bool checked) {
            emit toggled(checked);
            if (messageCallback_) {
                messageCallback_(checkBox_->text() + "：" + (checked ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
            }
        });
    }

    ~BoolForCheckBox() override {
        QObject::disconnect(connection_);
    }

    BoolForCheckBox(const BoolForCheckBox &) = delete;
    BoolForCheckBox &operator=(const BoolForCheckBox &) = delete;
    BoolForCheckBox(BoolForCheckBox &&) = delete;
    BoolForCheckBox &operator=(BoolForCheckBox &&) = delete;

    [[nodiscard]] bool value() const { return checkBox_->isChecked(); }
    [[nodiscard]] QCheckBox *checkBox() const { return checkBox_; }

    void setValue(const bool &v) const { checkBox_->setChecked(v); }

signals:
    void toggled(bool checked);

private:
    QPointer<QCheckBox> checkBox_;
    QMetaObject::Connection connection_;
    std::function<void(const QString &)> messageCallback_;
};
