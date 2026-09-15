#pragma once
#include <functional>
#include <utility>
#include <vector>
#include <QFrame>
#include <QList>
#include <QMainWindow>
#include <QStackedWidget>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceHub.h"
#include "Workbench/CollectionBar.h"
#include "Workbench/DevicePage.h"
#include "Workbench/TaskPage.h"

// ============================================================
// WorkbenchWindow — 主窗口（2026-09-14 新工作台，取代 AppWindow + 三个 Dock + 全局状态栏）
//
// 顶部合集栏 + 页面栈：每台设备一页（同一个通用 DevicePage，内容由设备自己给），点合集栏的标签切页；
// 合集栏状态点：连接态接设备的 connectionChanged（事件驱动，2026-09-15）；占用态没有事件，点标签时现问。
// 任一采集卡连上 / 断开，窗口汇总发 daqAvailableChanged（携带已连接的采集卡名单）给任务页。
// 挂装配根里的五台（视强云台、铭辰云台、国实卡、国耀卡两种规格各一台）与一个采集任务页（第一版固定一个）；新增设备 / 任务的入口还没有。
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

        // 设备页 + 任务页的可选设备：显示名只写这一处（合集栏标签与任务页右栏共用）。
        const auto gimbal = [&](DevicePage &page, GMBDeviceBase &dev, const QString &name, const QString &sub)
        {
            addPage(*bar, *stack, page, dev.device(), name, sub);
            taskPage_.addGimbal(dev, name);
        };
        const auto card = [&](DevicePage &page, DAQDeviceBase &dev, const QString &name, const QString &sub)
        {
            addPage(*bar, *stack, page, dev.device(), name, sub);
            taskPage_.addCard(dev, name);
            daqs_.push_back(&dev);
            connect(&dev.device(), &DeviceBase::connectionChanged, this, &WorkbenchWindow::publishDaqAvailable);
        };
        gimbal(sqafPage_, hub_.sqaf(), QStringLiteral("视强云台"), QStringLiteral("串口 · Pelco-D"));
        gimbal(mcztPage_, hub_.mczt(), QStringLiteral("铭辰云台"), QStringLiteral("网口 · 200 Hz 回显"));
        card(hfnlPage_, hub_.hfnl(), QStringLiteral("国实采集卡"), QStringLiteral("网口 · HOM / CDL"));
        card(lidarq450Page_, hub_.lidarq450(), QStringLiteral("国耀采集卡 450×200"), QStringLiteral("网口 · 常发流"));
        card(lidarq640Page_, hub_.lidarq640(), QStringLiteral("国耀采集卡 640×128"), QStringLiteral("网口 · 常发流"));
        taskTab_ = bar->addTask(QStringLiteral("采集任务"), QStringLiteral("一台云台 + 多张采集卡"), stack->addWidget(&taskPage_));
        connect(&taskPage_, &TaskPage::runStateChanged, this, &WorkbenchWindow::refreshStates);
        connect(this, &WorkbenchWindow::daqAvailableChanged, &taskPage_, &TaskPage::setAvailableCards);
        connect(bar, &CollectionBar::pageRequested, stack, &QStackedWidget::setCurrentIndex);
        connect(bar, &CollectionBar::pageRequested, this, &WorkbenchWindow::refreshStates);
        refreshStates();
    }

signals:
    // 任一采集卡连上 / 断开时发，**携带当前已连接的全部采集卡**（2026-09-15 用户定：接收方不必再逐台回头问）。
    // 任务页据此刷可选采集卡的状态；将来多个任务页都接这一个信号。
    void daqAvailableChanged(const QList<DAQDeviceBase *> &available);

private:
    void addPage(CollectionBar &bar, QStackedWidget &stack, DevicePage &page, DeviceBase &device,
                 const QString &name, const QString &sub)
    {
        const int index = stack.addWidget(&page);
        auto *tab = bar.addDevice(name, sub, index);
        tabs_.emplace_back(device, tab);
        connect(&device, &DeviceBase::connectionChanged, tab, &CollectionTab::setConnected); // 连接态事件驱动
    }

    // 汇总已连接的采集卡并发出（由任一采集卡的 connectionChanged 触发）。连接真值现问 isOpen——事件只决定何时问。
    void publishDaqAvailable()
    {
        QList<DAQDeviceBase *> available;
        for (auto *daq : daqs_)
            if (daq->device().isOpen())
                available.append(daq);
        emit daqAvailableChanged(available);
    }

    // 现问全部设备的占用：锁没锁住、谁占着（连接态走信号，不在此）。**只作显示**——真正的判定在点开始时拿锁，
    // 所以在一个页面上停着不切时，状态点不会自己变（用户定的取舍）。
    void refreshStates()
    {
        for (const auto &[device, tab] : tabs_)
            tab->setLock(device.get().isLocked(), device.get().holder());
        taskTab_->setRunning(taskPage_.running());
        taskPage_.refreshStates(); // 占用状态与计划预览（安装标定可能刚在设备页改过）
    }

    DeviceHub hub_{this};
    DevicePage sqafPage_{hub_.sqaf()};
    DevicePage mcztPage_{hub_.mczt()};
    DevicePage hfnlPage_{hub_.hfnl()};
    DevicePage lidarq450Page_{hub_.lidarq450()};
    DevicePage lidarq640Page_{hub_.lidarq640()};
    TaskPage taskPage_; // 任务协程持设备引用：同样声明在 hub_ 之后、先于设备析构
    CollectionTab *taskTab_ = nullptr; // 归合集栏布局
    std::vector<DAQDeviceBase *> daqs_; // 采集卡名单（汇总 daqAvailableChanged 用；设备归 hub_）

    // 合集栏标签与它对应的设备（刷状态用；标签归布局，设备归 hub_）。
    std::vector<std::pair<std::reference_wrapper<DeviceBase>, CollectionTab *>> tabs_;
};
