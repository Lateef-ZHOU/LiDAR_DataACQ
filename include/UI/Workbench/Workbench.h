#pragma once
#include <array>
#include <functional>
#include <vector>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QString>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include "Device/DeviceHub.h"
#include "Task/Fixed/FixedTask.h"
#include "Task/Cycle/CycleTask.h"
#include "Task/Snake/SnakeTask.h"

// ============================================================
// Workbench — 整个工作台的 **C++ 那一半**（外壳是 Workbench.qml）
//
// 形制与其余各处一致：**C++ 持值与零件，QML 管怎么摆**。
// 本类持设备装配根与三个具体任务，交出 pages（恒定身份）与 statuses（运行状态）——
// **QML 契约的唯一事实源写在 Workbench.qml 的头注**（含两张表为什么要分开）。
//
// 设备 statusChanged 与任务 runChanged 都汇入 refresh()，现读各对象再生成状态表。
// 设备通知使用队列连接，避开 final_suspend 放锁时的中间状态；
// TaskBase 自行刷新任务状态，本类不代任务维护进度。
//
// engine_ 最后声明、最先析构：QML 拆除自有图表后，业务设备再停止线程并销毁。
class Workbench final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList pages READ pages CONSTANT)
    Q_PROPERTY(QVariantList statuses READ statuses NOTIFY statusesChanged)
    Q_PROPERTY(int currentPage READ currentPage WRITE setCurrentPage NOTIFY currentPageChanged)

public:
    explicit Workbench(QObject *parent = nullptr) : QObject(parent)
    {
        // 名单来自装配根、显示名与副标题由设备自述（DeviceBase::displayName / subtitle）：本类只登记，不见型号名。
        const auto gimbal = [&](GMBDeviceBase &dev)
        {
            addDevice(dev.device());
            for (TaskBase &task : tasks_)
                task.addGimbal(dev);
        };
        const auto card = [&](DAQDeviceBase &dev)
        {
            addDevice(dev.device());
            for (TaskBase &task : tasks_)
                task.addCard(dev);
        };
        for (GMBDeviceBase &dev : hub_.gimbals())
            gimbal(dev);
        for (DAQDeviceBase &dev : hub_.cards())
            card(dev);

        // 具体任务提供业务页面，工作台只装配公共外壳和它交出的内容。
        for (TaskBase &task : tasks_)
        {
            pages_ << QVariantMap{
                {QStringLiteral("kind"), QStringLiteral("task")},
                {QStringLiteral("name"), task.displayName()},
                {QStringLiteral("subtitle"), task.subtitle()},
                {QStringLiteral("page"), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskPage.qml"))},
                {QStringLiteral("props"),
                 QVariantMap{{QStringLiteral("logSource"), QVariant::fromValue(static_cast<QObject *>(&task))},
                             {QStringLiteral("viewTemplate"), task.viewTemplate().toVariantMap()},
                             {QStringLiteral("planTemplate"), task.planTemplate().toVariantMap()},
                             {QStringLiteral("selectionTemplate"), task.selectionTemplate().toVariantMap()},
                             {QStringLiteral("saveTemplate"), task.saveTemplate().toVariantMap()},
                             {QStringLiteral("runTemplate"), task.runTemplate().toVariantMap()}}}};
            connect(&task, &TaskBase::runChanged, this, &Workbench::refresh);
        }

        // **先扫一遍状态再建 QML 树**：statuses 与 pages 逐项对位是契约，合集栏的标签一出生就按下标读它，
        // 空表会让第一次求值报错。此刻 statusesChanged 没有接收者，白发一次，无妨。
        refresh();
        engine_.setInitialProperties({{QStringLiteral("workbench"), QVariant::fromValue(this)}});
        engine_.load(QUrl(QStringLiteral("qrc:/qt/qml/Lidar/Workbench.qml")));
    }

    // QML 根窗口起没起来（main 据此决定要不要进事件循环）。
    [[nodiscard]] bool ready() const { return !engine_.rootObjects().isEmpty(); }

    [[nodiscard]] QVariantList pages() const { return pages_; }
    [[nodiscard]] QVariantList statuses() const { return statuses_; }
    [[nodiscard]] int currentPage() const { return currentPage_; }

    void setCurrentPage(const int index)
    {
        if (currentPage_ == index)
            return;
        currentPage_ = index;
        Q_EMIT currentPageChanged();
    }

Q_SIGNALS:
    void statusesChanged();
    void currentPageChanged();

private Q_SLOTS:
    // 现问全部设备与任务的状态，重发一份 statuses；不回写任务进度。
    // 三种时机：构造期先扫一遍（QML 建树之前）、设备喊 statusChanged、任务运行状态改变。**只作显示**——真正的判定仍是拿锁。
    void refresh()
    {
        statuses_.clear();
        for (const auto &row : devices_)
        {
            const DeviceBase &dev = row;
            statuses_ << QVariantMap{
                {QStringLiteral("state"), dev.isLocked() ? QStringLiteral("locked")
                                          : dev.isOpen() ? QStringLiteral("open")
                                                         : QStringLiteral("off")},
                {QStringLiteral("tip"), dev.displayName() + QStringLiteral(" · ") + dev.subtitle()
                                       + QStringLiteral(" · ") + dev.status()}};
        }
        // **statuses_ 与 pages_ 逐项对位**：下面这条的次序必须与构造体里入列的次序一致。
        for (TaskBase &task : tasks_)
            statuses_ << QVariantMap{
                {QStringLiteral("state"), task.running() ? QStringLiteral("running") : QStringLiteral("off")},
                {QStringLiteral("tip"), task.displayName() + QStringLiteral(" · ") +
                                            (task.running() ? QStringLiteral("运行中") : QStringLiteral("空闲"))}};
        Q_EMIT statusesChanged();
    }

private:
    void addDevice(DeviceBase &device)
    {
        QVariantList sections;
        for (const auto &section : device.sectionTemplates())
            sections << section.toVariantMap();
        pages_ << QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("device")},
            {QStringLiteral("name"), device.displayName()},
            {QStringLiteral("subtitle"), device.subtitle()},
            {QStringLiteral("page"), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/DevicePage.qml"))},
            {QStringLiteral("props"),
             QVariantMap{
                 {QStringLiteral("device"), QVariant::fromValue(static_cast<QObject *>(&device))},
                 {QStringLiteral("sectionTemplates"), sections},
                 {QStringLiteral("charts"), device.chartTemplate().toVariantMap()}}}};
        devices_.emplace_back(device);
        // 设备状态统一汇入 refresh；排队读取避开放锁时的中间状态。
        connect(&device, &DeviceBase::statusChanged, this, &Workbench::refresh, Qt::QueuedConnection);
    }

    // **声明序 = 构造序，析构逆序**，这三样的次序是硬的：
    //   hub_      最先出生、最后死 —— 设备活得比页面长；
    //   三个任务  次之 —— 协程持设备引用，必须先于设备死；
    //   engine_   **最末声明 ⇒ 最先死** —— QML 树要在设备还活着的时候拆掉，
    //             否则页面里那些按名读设备属性的绑定会去碰已经没了的对象。
    DeviceHub hub_{this};
    FixedTask fixed_;
    CycleTask cycle_;
    SnakeTask snake_;
    const std::array<std::reference_wrapper<TaskBase>, 3> tasks_{fixed_, cycle_, snake_};

    QVariantList pages_;    // 一次建好、此后恒定（见类注）
    QVariantList statuses_; // 每次重扫换一份
    int currentPage_ = 0;

    // 合集栏上有哪几台（刷状态用；名字问设备自己）。
    std::vector<std::reference_wrapper<DeviceBase>> devices_;

    QQmlApplicationEngine engine_; // 见上：声明在最末是刻意的
};
