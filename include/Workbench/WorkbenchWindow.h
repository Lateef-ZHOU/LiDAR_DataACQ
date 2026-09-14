#pragma once
#include <QFrame>
#include <QMainWindow>
#include <QStackedWidget>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceHub.h"
#include "Workbench/CollectionBar.h"
#include "Workbench/DevicePage.h"

// ============================================================
// WorkbenchWindow — 主窗口（2026-09-14 新工作台，取代 AppWindow + 三个 Dock + 全局状态栏）
//
// 顶部合集栏 + 页面栈：每台设备一页（同一个通用 DevicePage，内容由设备自己给），点合集栏的标签切页；
// 标签的状态点接页面的 connectedChanged。
// 挂装配根里的五台（视强云台、铭辰云台、国实卡、国耀卡两种规格各一台）；任务页、新增设备 / 任务、编排控件都还没有。
//
// **成员声明序 = 构造序，析构逆序**：
//   hub_   先出生、后死——设备与它们的图表活得比页面长；
//   页面   后出生、先死——页面析构时先把借来的图表摘出去（见 DevicePage 类注），再从页面栈里摘掉自己；
//          设备随后删自己的图表，无双删。测试协程如今住设备里，由设备自己在析构时收场。
// 页面栈与合集栏是窗口的子控件，由 ~QMainWindow 基类收尾，那时页面已经不在栈里了。
// ============================================================
class WorkbenchWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit WorkbenchWindow(QWidget *parent = nullptr) : QMainWindow(parent)
    {
        setWindowTitle(QStringLiteral("LiDAR 数据采集系统 V7.00"));

        auto *bar = new CollectionBar;
        auto *line = new QFrame;
        line->setFrameShape(QFrame::HLine);
        line->setFrameShadow(QFrame::Sunken);
        auto *stack = new QStackedWidget;

        auto *central = new QWidget;
        auto *v = new QVBoxLayout(central);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addWidget(bar);
        v->addWidget(line);
        v->addWidget(stack, 1);
        setCentralWidget(central);

        addPage(*bar, *stack, sqafPage_, QStringLiteral("视强云台"), QStringLiteral("串口 · Pelco-D"));
        addPage(*bar, *stack, mcztPage_, QStringLiteral("铭辰云台"), QStringLiteral("网口 · 200 Hz 回显"));
        addPage(*bar, *stack, hfnlPage_, QStringLiteral("国实采集卡"), QStringLiteral("网口 · HOM / CDL"));
        addPage(*bar, *stack, lidarq450Page_, QStringLiteral("国耀采集卡 450×200"), QStringLiteral("网口 · 常发流"));
        addPage(*bar, *stack, lidarq640Page_, QStringLiteral("国耀采集卡 640×128"), QStringLiteral("网口 · 常发流"));
        connect(bar, &CollectionBar::pageRequested, stack, &QStackedWidget::setCurrentIndex);
    }

private:
    static void addPage(CollectionBar &bar, QStackedWidget &stack, DevicePage &page, const QString &name,
                        const QString &sub)
    {
        const int index = stack.addWidget(&page);
        auto *tab = bar.addDevice(name, sub, index);
        connect(&page, &DevicePage::connectedChanged, tab, &CollectionTab::setConnected);
    }

    DeviceHub hub_{this};
    DevicePage sqafPage_{hub_.sqaf()};
    DevicePage mcztPage_{hub_.mczt()};
    DevicePage hfnlPage_{hub_.hfnl()};
    DevicePage lidarq450Page_{hub_.lidarq450()};
    DevicePage lidarq640Page_{hub_.lidarq640()};
};
