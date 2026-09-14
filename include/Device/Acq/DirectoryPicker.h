#pragma once
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QString>
#include <QWidget>

// ============================================================
// DirectoryPicker — 保存目录选择（路径框 + "浏览…" 弹系统的选文件夹对话框）
//
// **住 AcqSaver 旁**（2026-09-14 随分区下沉到设备栈）：它选的就是落盘根目录，两台采集卡官邸的设备控制共用。
// 路径框也能直接手改；取值时原样交出，不存在的目录由落盘那一侧 mkpath。
// ============================================================
class DirectoryPicker final : public QWidget
{
    Q_OBJECT
public:
    explicit DirectoryPicker(const QString &initial, QWidget *parent = nullptr)
        : QWidget(parent), edit_(new QLineEdit(QDir::toNativeSeparators(initial)))
    {
        // 没有行标签（让出宽度给路径），靠占位字与悬停提示说明这是什么。
        edit_->setPlaceholderText(QStringLiteral("保存目录"));
        edit_->setToolTip(QStringLiteral("保存目录"));
        auto *browse = new QPushButton(QStringLiteral("浏览…"));
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(edit_, 1);
        h->addWidget(browse);
        connect(browse, &QPushButton::clicked, this, &DirectoryPicker::choose);
    }

    [[nodiscard]] QString path() const { return QDir::fromNativeSeparators(edit_->text().trimmed()); }

private slots:
    void choose()
    {
        const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择保存目录"), path());
        if (!dir.isEmpty())
            edit_->setText(QDir::toNativeSeparators(dir));
    }

private:
    QLineEdit *edit_; // 布局接管所有权
};
