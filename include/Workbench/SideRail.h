#pragma once
#include <QFrame>
#include <QList>
#include <QScrollArea>
#include <QScrollBar>
#include <QString>
#include <QStyle>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceBase/CollapsibleSection.h"
#include "Device/DeviceBase/DeviceLog.h"
#include "Workbench/LogPanel.h"

// ============================================================
// makeSideRail — 设备页与任务页共用的右栏：上部是若干可折叠分区（内容多了就滚动），右下是日志。
//
// **对齐**（2026-09-15 修）：从前两页各抄一份搭法，分区在滚动区里带 8 px 边距、日志直接挂外层不带边距，
// 日志就比上面的分区宽出一截；竖滚动条一出现，上面又再窄一条。现在两部分左右边距相同，且滚动条出现 /
// 消失时，日志的右边距跟着让出 / 收回滚动条的宽度——上下两部分始终同宽。
// 返回的控件固定宽度，交给调用方放进布局（所有权随之交出）。
// ============================================================
[[nodiscard]] inline QWidget *makeSideRail(const QList<CollapsibleSection *> &sections, const DeviceLog &log)
{
    constexpr int kWidth = 400;
    constexpr int kGap = 8;

    auto *body = new QWidget;
    auto *column = new QVBoxLayout(body);
    column->setContentsMargins(kGap, kGap, kGap, kGap);
    column->setSpacing(kGap);
    for (auto *section : sections)
        column->addWidget(section);
    column->addStretch();

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(body);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *logSection = new CollapsibleSection(QStringLiteral("日志"));
    logSection->addWidget(new LogPanel(log));
    auto *logBox = new QWidget;
    auto *logLayout = new QVBoxLayout(logBox);
    logLayout->setContentsMargins(kGap, 0, kGap, kGap);
    logLayout->addWidget(logSection);

    auto *rail = new QWidget;
    rail->setFixedWidth(kWidth);
    auto *v = new QVBoxLayout(rail);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    v->addWidget(scroll, 1);
    v->addWidget(logBox);

    // 竖滚动条按需出现（range 上限 > 0 即出现）：日志右边距同步让出它的宽度。上下文 = 日志布局，随右栏一起亡。
    const QScrollBar *bar = scroll->verticalScrollBar();
    const int barWidth = scroll->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, bar);
    QObject::connect(bar, &QScrollBar::rangeChanged, logLayout, [logLayout, barWidth](int, const int max)
                     { logLayout->setContentsMargins(kGap, 0, kGap + (max > 0 ? barWidth : 0), kGap); });
    return rail;
}
