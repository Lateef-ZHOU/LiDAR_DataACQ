#pragma once
#include <QDateTime>
#include <QFont>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceBase/DeviceLog.h"

// ============================================================
// LogPanel — 设备页底部的日志通栏（只读、可折叠）
//
// 接一台设备的 DeviceLog：出生时铺开环里已有的条目，此后逐条接 appended。编辑框的最大行数与环同长，
// 多出来的由编辑框自己丢掉最旧的一行——显示与存储是同一个"最近几十条"。
// 一行一条放底部通栏而不是右栏：日志一句常有四五十个字，窄栏会折成两三行（界面草图时定的）。
// ============================================================
class LogPanel final : public QWidget
{
    Q_OBJECT
public:
    explicit LogPanel(const DeviceLog &log, QWidget *parent = nullptr)
        : QWidget(parent), text_(new QPlainTextEdit), toggle_(new QToolButton)
    {
        auto *title = new QLabel(QStringLiteral("日志"));
        QFont bold = title->font();
        bold.setBold(true);
        title->setFont(bold);
        toggle_->setAutoRaise(true);
        toggle_->setText(QStringLiteral("收起"));

        auto *head = new QHBoxLayout;
        head->setContentsMargins(8, 2, 8, 2);
        head->addWidget(title);
        head->addStretch();
        head->addWidget(toggle_);

        text_->setReadOnly(true);
        text_->setMaximumBlockCount(DeviceLog::kCapacity);
        text_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        text_->setFixedHeight(150);

        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addLayout(head);
        v->addWidget(text_);

        for (const auto &e : log.entries())
            appendLine(e.at, e.text);
        connect(&log, &DeviceLog::appended, this, &LogPanel::appendLine);
        connect(toggle_, &QToolButton::clicked, this, &LogPanel::toggle);
    }

private slots:
    void appendLine(const QDateTime &at, const QString &text)
    {
        text_->appendPlainText(at.toString(QStringLiteral("HH:mm:ss  ")) + text);
    }

    // 折叠只藏编辑框，标题行留着——折起来也看得见"这里有日志"。
    void toggle()
    {
        text_->setVisible(!text_->isVisible());
        toggle_->setText(text_->isVisible() ? QStringLiteral("收起") : QStringLiteral("展开"));
    }

private:
    QPlainTextEdit *text_; // 布局接管所有权
    QToolButton *toggle_;
};
