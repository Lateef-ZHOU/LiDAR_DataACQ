#pragma once
#include <QFrame>
#include <QList>
#include <QScrollArea>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceBase/CollapsibleSection.h"
#include "Device/DeviceBase/DeviceLog.h"
#include "Workbench/LogPanel.h"

// ============================================================
// makeSideRail — 设备页与任务页共用的右栏：若干可折叠分区自上而下排，**日志是最后一块**，整栏一起滚动。
//
// **日志与其他分区同层**（2026-09-15 用户裁定）：日志曾单独钉在右下角，于是它与滚动区里的分区不在同一层，
// 宽度对不齐；为此监听滚动条出没去同步边距，维护成本高。改成同层之后边距天然一致，那段联动随之删除。
// 返回的控件固定宽度，交给调用方放进布局（所有权随之交出）。
// ============================================================
[[nodiscard]] inline QWidget *makeSideRail(const QList<CollapsibleSection *> &sections, const DeviceLog &log)
{
    auto *body = new QWidget;
    auto *column = new QVBoxLayout(body);
    column->setContentsMargins(8, 8, 8, 8);
    column->setSpacing(8);
    for (auto *section : sections)
        column->addWidget(section);
    auto *logSection = new CollapsibleSection(QStringLiteral("日志"));
    logSection->addWidget(new LogPanel(log));
    column->addWidget(logSection);
    column->addStretch();

    auto *rail = new QScrollArea;
    rail->setFixedWidth(400);
    rail->setWidgetResizable(true);
    rail->setWidget(body);
    rail->setFrameShape(QFrame::NoFrame);
    rail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return rail;
}
