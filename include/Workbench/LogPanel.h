#pragma once
#include <QDateTime>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QString>
#include <QWidget>
#include "Device/DeviceBase/DeviceLog.h"

// ============================================================
// LogPanel — 设备页 / 任务页右栏里的日志框（只读）
//
// 接一台设备的 DeviceLog：出生时铺开环里已有的条目，此后逐条接 appended。最大行数与环同长，多出来的
// 由编辑框自己丢掉最旧的一行——显示与存储是同一个"最近几十条"。
// 放右栏而不是底部通栏（2026-09-14 用户调整：每行字不多，不该占整个页面的宽度）；2026-09-15 起是右栏最后一块分区，与其他分区同层滚动。
// 展开 / 收起交给外面的 CollapsibleSection。
// ============================================================
class LogPanel final : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit LogPanel(const DeviceLog &log, QWidget *parent = nullptr) : QPlainTextEdit(parent)
    {
        setReadOnly(true);
        setMaximumBlockCount(DeviceLog::kCapacity);
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setFixedHeight(220);

        for (const auto &e : log.entries())
            appendLine(e.at, e.text);
        connect(&log, &DeviceLog::appended, this, &LogPanel::appendLine);
    }

private slots:
    void appendLine(const QDateTime &at, const QString &text)
    {
        appendPlainText(at.toString(QStringLiteral("HH:mm:ss  ")) + text);
    }
};
