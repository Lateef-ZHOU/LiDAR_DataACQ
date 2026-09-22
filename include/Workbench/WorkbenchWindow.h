#pragma once
#include <functional>
#include <utility>
#include <vector>
#include <QFrame>
#include <QMainWindow>
#include <QPointer>
#include <QStackedWidget>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceHub.h"
#include "Workbench/CollectionBar.h"
#include "Workbench/QmlHost.h"
#include "Workbench/TaskPage.h"

// ============================================================
// WorkbenchWindow — 主窗口（2026-09-14 新工作台，取代 AppWindow + 三个 Dock + 全局状态栏）
//
// 顶部合集栏 + 页面栈：每台设备一页（同一个通用 DevicePage，内容由设备自己给），点合集栏的标签切页；
// 挂装配根里的五台（视强云台、铭辰云台、国实卡、国耀卡两种规格各一台）与一个采集任务页（第一版固定一个）；新增设备 / 任务的入口还没有。
//
// **状态只有一条通路**（2026-09-21 用户定案）：每台设备的 `statusChanged` 一律接到本窗口的
// `refreshStates()`，那一口**现问全部设备**（连接 / 占用 / 占用者）并喂给合集栏与任务页。
//   · 为什么不按设备分发：状态是**全局一张表**（任务页要看全部云台与全部卡），一台变了就重扫一遍
//     最省心，也最不容易漏——从前"连接态接 connectionChanged、占用态点标签时现问"分两条路走，
//     漏掉的那几处正是用户报的 bug（云台那栏一直写着未连接）。五台设备重扫一遍是纳秒级的事。
//   · **队列连接**：设备喊话的那一拍协程可能正卡在收尾中途（放锁的回执是在 `final_suspend` 里
//     促调的，那时 `coro_->done()` 还是假），同步刷会读到"仍在运行"的中间态，此后再无人来纠正。
//     绕一轮事件循环，读到的就是尘埃落定后的事实。
// 顺带退场：`daqAvailableChanged` / `TaskPage::setAvailableCards` / `daqs_` 名单——
// 任务页如今直接问每张卡 `isOpen()`，不必再由窗口汇总一份名单递过去（少一份账）。
//
// **成员声明序 = 构造序，析构逆序**：
//   hub_   先出生、后死——设备与它们的图表活得比页面长；
//   页面   后出生、先死——页面析构时先把借来的图表摘出去（见 DevicePage / QmlHost 类注），
//          设备随后删自己的图表，无双删。测试协程如今住设备里，由设备自己在析构时收场。
//
// **设备页由本窗口的析构体手动删**（2026-09-21）：页面归页面栈（QMainWindow 的孙辈）所有，
// 那一层要到 ~QMainWindow 才收尾——而基类析构在成员之后，设备那时已经没了，摘还图表就摘了个空。
// 所以析构体第一件事是逐个删页面（删了自会从栈里摘掉自己），此后才轮到 hub_。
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
        const auto gimbal = [&](GMBDeviceBase &dev, const QString &name, const QString &sub)
        {
            addPage(*bar, *stack, dev.device(), name, sub);
            taskPage_.addGimbal(dev, name);
        };
        const auto card = [&](DAQDeviceBase &dev, const QString &name, const QString &sub)
        {
            addPage(*bar, *stack, dev.device(), name, sub);
            taskPage_.addCard(dev, name);
        };
        gimbal(hub_.sqaf(), QStringLiteral("视强云台"), QStringLiteral("串口 · Pelco-D"));
        gimbal(hub_.mczt(), QStringLiteral("铭辰云台"), QStringLiteral("网口 · 200 Hz 回显"));
        card(hub_.hfnl(), QStringLiteral("国实采集卡"), QStringLiteral("网口 · HOM / CDL"));
        card(hub_.lidarq450(), QStringLiteral("国耀采集卡 450×200"), QStringLiteral("网口 · 常发流"));
        card(hub_.lidarq640(), QStringLiteral("国耀采集卡 640×128"), QStringLiteral("网口 · 常发流"));
        // 任务页也整页是 QML 了（2026-09-22）：本类只把那个 QObject 注进去，摆放全在 TaskPage.qml。
        auto *taskBody = new QmlHost(
            QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/TaskPage.qml")),
            {{QStringLiteral("task"), QVariant::fromValue(static_cast<QObject *>(&taskPage_))}});
        pages_.emplace_back(taskBody); // 与设备页同列：由本类析构体提前删，见类注
        taskTab_ = bar->addTask(QStringLiteral("采集任务"), QStringLiteral("一台云台 + 多张采集卡"),
                                stack->addWidget(taskBody));
        connect(&taskPage_, &TaskPage::runStateChanged, this, &WorkbenchWindow::refreshStates);
        connect(bar, &CollectionBar::pageRequested, stack, &QStackedWidget::setCurrentIndex);
        connect(bar, &CollectionBar::pageRequested, this, &WorkbenchWindow::refreshStates);
        refreshStates();
    }

    ~WorkbenchWindow() override
    {
        for (const auto &page : pages_) // 先于 hub_ 与 taskPage_，理由见类注
            delete page.data();
    }

private:
    // **五台设备的页面内容如今全是 QML**（2026-09-21 迁完）：QmlHost 只是个宿主，
    // 它仍是 QWidget，于是还能原样塞进现在这个页面栈——外壳自己迁 QML 是最后一步。
    void addPage(CollectionBar &bar, QStackedWidget &stack, DeviceBase &device, const QString &name,
                 const QString &sub)
    {
        auto *body = new QmlHost(device);
        pages_.emplace_back(body);
        const int index = stack.addWidget(body);
        auto *tab = bar.addDevice(name, sub, index);
        tabs_.emplace_back(device, tab);
        // 状态的唯一入口（见类注）：哪台变了都重扫一遍。队列连接的理由同样在类注。
        connect(&device, &DeviceBase::statusChanged, this, &WorkbenchWindow::refreshStates, Qt::QueuedConnection);
    }

    // 现问全部设备的状态，喂给合集栏与任务页。三种时机：设备喊 statusChanged、点标签切页、任务点开始 / 停止。
    // **只作显示**——真正的判定仍是点开始那一刻的拿锁。
    void refreshStates()
    {
        for (const auto &[device, tab] : tabs_)
            tab->setDeviceStatus(device.get().isOpen(), device.get().isLocked(), device.get().status());
        taskTab_->setRunning(taskPage_.running());
        taskPage_.refreshStates(); // 占用状态与计划预览（安装标定可能刚在设备页改过）
    }

    DeviceHub hub_{this};
    std::vector<QPointer<QWidget>> pages_; // 五个设备页 + 任务页（归页面栈删，但由本类析构体提前删——见类注）
    TaskPage taskPage_; // 任务协程持设备引用：同样声明在 hub_ 之后、先于设备析构（如今是 QObject，皮在 QML）
    CollectionTab *taskTab_ = nullptr; // 归合集栏布局

    // 合集栏标签与它对应的设备（刷状态用；标签归布局，设备归 hub_）。
    std::vector<std::pair<std::reference_wrapper<DeviceBase>, CollectionTab *>> tabs_;
};
