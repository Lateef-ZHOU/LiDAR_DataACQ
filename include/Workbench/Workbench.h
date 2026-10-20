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
#include "Workbench/TaskPage.h"

// ============================================================
// Workbench — 整个工作台的 **C++ 那一半**（外壳是 Workbench.qml）
//
// 形制与其余各处一致：**C++ 持值与零件，QML 管怎么摆**。
// 本类持设备装配根与三个固定编排的任务页，交出 pages（恒定身份）与 statuses（运行状态）——
// **QML 契约的唯一事实源写在 Workbench.qml 的头注**（含两张表为什么要分开）。
//
// **状态只有一条通路**（用户定）：每台设备的 `statusChanged` 一律接到 `refresh()`，
// 那一口**现问全部设备**并重发 statuses。
//   · 为什么不按设备分发：状态是**全局一张表**（任务页要看全部云台与全部卡），一台变了就重扫一遍
//     每次读取七台设备和三个任务的当前状态。
//   · **队列连接**：设备喊话的那一拍协程可能正卡在收尾中途（放锁是在 `final_suspend` 里做的，
//     那时 `coro_->done()` 还是假），同步刷会读到"仍在运行"的中间态，此后再无人来纠正。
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
            for (auto &task : tasks_)
                task.addGimbal(dev);
        };
        const auto card = [&](DAQDeviceBase &dev)
        {
            addDevice(dev.device());
            for (auto &task : tasks_)
                task.addCard(dev);
        };
        for (GMBDeviceBase &dev : hub_.gimbals())
            gimbal(dev);
        for (DAQDeviceBase &dev : hub_.cards())
            card(dev);

        // 每页拥有自己的设置、任务与日志源；共享同一套页面布局。
        for (auto &task : tasks_)
        {
            pages_ << QVariantMap{
                {QStringLiteral("kind"), QStringLiteral("task")},
                {QStringLiteral("name"), task.displayName()},
                {QStringLiteral("subtitle"), task.subtitle()},
                {QStringLiteral("page"), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskPage.qml"))},
                {QStringLiteral("props"),
                 QVariantMap{{QStringLiteral("task"), QVariant::fromValue(static_cast<QObject *>(&task))}}}};
            connect(&task, &TaskPage::runStateChanged, this, &Workbench::refresh);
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
    // 现问全部设备的状态，重发一份 statuses，并让任务页重扫运行态。
    // 三种时机：构造期先扫一遍（QML 建树之前）、设备喊 statusChanged、任务点开始 / 停止。**只作显示**——真正的判定仍是拿锁。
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
                {QStringLiteral("tip"), dev.displayName() + QStringLiteral(" · ") + dev.status()}};
        }
        // **statuses_ 与 pages_ 逐项对位**：下面这条的次序必须与构造体里入列的次序一致。
        for (auto &task : tasks_)
            statuses_ << QVariantMap{
                {QStringLiteral("state"), task.running() ? QStringLiteral("running") : QStringLiteral("off")},
                {QStringLiteral("tip"), task.displayName() + QStringLiteral(" · ") +
                                            (task.running() ? QStringLiteral("运行中") : QStringLiteral("空闲"))}};
        Q_EMIT statusesChanged();
        for (auto &task : tasks_)
            task.refreshRunState();
    }

private:
    void addDevice(DeviceBase &device)
    {
        QVariantList urls;
        for (const QUrl &url : device.sectionUrls())
            urls << url;
        pages_ << QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("device")},
            {QStringLiteral("name"), device.displayName()},
            {QStringLiteral("subtitle"), device.subtitle()},
            {QStringLiteral("page"), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/DevicePage.qml"))},
            {QStringLiteral("props"),
             QVariantMap{
                 {QStringLiteral("device"), QVariant::fromValue(static_cast<QObject *>(&device))},
                 {QStringLiteral("sectionUrls"), urls},
                 {QStringLiteral("chartsQml"), device.chartsQml()}}}};
        devices_.emplace_back(device);
        // 状态的唯一入口（见类注）：哪台变了都重扫一遍。队列连接的理由同样在类注。
        connect(&device, &DeviceBase::statusChanged, this, &Workbench::refresh, Qt::QueuedConnection);
    }

    // **声明序 = 构造序，析构逆序**，这三样的次序是硬的：
    //   hub_      最先出生、最后死 —— 设备活得比页面长；
    //   tasks_    次之 —— 协程持设备引用，必须先于设备死；
    //   engine_   **最末声明 ⇒ 最先死** —— QML 树要在设备还活着的时候拆掉，
    //             否则页面里那些按名读设备属性的绑定会去碰已经没了的对象。
    DeviceHub hub_{this};
    std::array<TaskPage, 3> tasks_{TaskPage{TaskShape::Fixed}, TaskPage{TaskShape::Cycle}, TaskPage{TaskShape::Snake}};

    QVariantList pages_;    // 一次建好、此后恒定（见类注）
    QVariantList statuses_; // 每次重扫换一份
    int currentPage_ = 0;

    // 合集栏上有哪几台（刷状态用；名字问设备自己）。
    std::vector<std::reference_wrapper<DeviceBase>> devices_;

    QQmlApplicationEngine engine_; // 见上：声明在最末是刻意的
};
