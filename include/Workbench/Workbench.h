#pragma once
#include <functional>
#include <utility>
#include <vector>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QString>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include "Device/DeviceHub.h"
#include "DockWidget/ChartWidget/ChartDemoData.h" // ⚠ 测试脚手架，验完连同两个 Q_INVOKABLE 一起删
#include "Workbench/TaskPage.h"

// ============================================================
// Workbench — 整个工作台的 **C++ 那一半**（2026-09-22：外壳迁 QML，取代 WorkbenchWindow）
//
// 形制与其余各处一致（本仓库第五次用同一手）：**C++ 持值与零件，QML 管怎么摆**。
// 本类持装配根与那一个任务对象，交出两样东西：
//   · `pages`    —— **一次建好、此后恒定**：每页的身份（名字 / 副标题 / 哪份 .qml / 注进去什么）。
//                   恒定是**结构要求**不是优化：这份名单一变 Repeater 就重建委托，
//                   页面连同里头的 VTK 管线会被拆了重搭。
//   · `statuses` —— 会变的那一半（状态点 + 悬停那行字），每次重扫都换一份。
// 两样分开，正是为了让"状态刷新"碰不到"页面身份"。
//
// **状态只有一条通路**（2026-09-21 用户定案）：每台设备的 `statusChanged` 一律接到 `refresh()`，
// 那一口**现问全部设备**并重发 statuses。
//   · 为什么不按设备分发：状态是**全局一张表**（任务页要看全部云台与全部卡），一台变了就重扫一遍
//     最省心，也最不容易漏。五台设备重扫一遍是纳秒级的事。
//   · **队列连接**：设备喊话的那一拍协程可能正卡在收尾中途（放锁是在 `final_suspend` 里做的，
//     那时 `coro_->done()` 还是假），同步刷会读到"仍在运行"的中间态，此后再无人来纠正。
//
// **析构次序是本类唯一的硬逻辑**：
//   ① 先把借给 QML 的图表摘回来（两层：parentItem 与 QObject parent）；
//   ② 再拆 QML 树；
//   ③ 最后成员按声明逆序死（taskPage_ 先于 hub_：协程持设备引用）。
// ①必须在②之前——图表归设备值持有，留在 QML 树里就会被连带删掉，设备析构时再删一次。
// （Widgets 时代这件事写在 QmlDevicePage 的析构里；如今没有那个宿主了，责任上收到这儿。）
// ============================================================
class Workbench final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList pages READ pages CONSTANT)
    Q_PROPERTY(QVariantList statuses READ statuses NOTIFY statusesChanged)
    Q_PROPERTY(int currentPage READ currentPage WRITE setCurrentPage NOTIFY currentPageChanged)

public:
    explicit Workbench(QObject *parent = nullptr) : QObject(parent)
    {
        // 显示名只写这一处（合集栏标签与任务页右栏共用）。
        const auto gimbal = [&](GMBDeviceBase &dev, const QString &name, const QString &sub)
        {
            addDevice(dev.device(), name, sub);
            taskPage_.addGimbal(dev, name);
        };
        const auto card = [&](DAQDeviceBase &dev, const QString &name, const QString &sub)
        {
            addDevice(dev.device(), name, sub);
            taskPage_.addCard(dev, name);
        };
        gimbal(hub_.sqaf(), QStringLiteral("视强云台"), QStringLiteral("串口 · Pelco-D"));
        gimbal(hub_.mczt(), QStringLiteral("铭辰云台"), QStringLiteral("网口 · 200 Hz 回显"));
        card(hub_.hfnl(), QStringLiteral("国实采集卡"), QStringLiteral("网口 · HOM / CDL"));
        card(hub_.lidarq450(), QStringLiteral("国耀采集卡 450×200"), QStringLiteral("网口 · 常发流"));
        card(hub_.lidarq640(), QStringLiteral("国耀采集卡 640×128"), QStringLiteral("网口 · 常发流"));

        // 任务页：与设备页同列，只是注进去的是任务对象而不是设备。
        pages_ << QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("task")},
            {QStringLiteral("name"), QStringLiteral("采集任务")},
            {QStringLiteral("sub"), QStringLiteral("一台云台 + 多张采集卡")},
            {QStringLiteral("page"), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/TaskPage.qml"))},
            {QStringLiteral("props"),
             QVariantMap{{QStringLiteral("task"), QVariant::fromValue(static_cast<QObject *>(&taskPage_))}}}};

        connect(&taskPage_, &TaskPage::runStateChanged, this, &Workbench::refresh);

        // ⚠ 测试脚手架：启动就把图灌满，否则空白图上试不出缩放 / 拖动（验完删）。
        fillDemoData();

        engine_.setInitialProperties({{QStringLiteral("workbench"), QVariant::fromValue(this)}});
        engine_.load(QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/Workbench.qml")));
        refresh();
    }

    ~Workbench() override
    {
        // **摘回借出去的图表**（见类注的析构次序）。这一步必须在 QML 树倒塌之前，而析构体
        // 恰好序于一切成员析构之前——engine_ 声明在最末、遂最先死，那之后 QML 树才没。
        for (const auto &row : devices_)
            for (QQuickItem *chart : row.first.get().chartItems())
            {
                chart->setParentItem(nullptr); // 场景图那条链
                chart->setParent(nullptr);     // 对象树那条链——图表归设备删，不随 QML 树死
            }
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
        emit currentPageChanged();
        refresh(); // 切页时顺带重扫一遍（安装标定可能刚在别的设备页改过）
    }

    // ── ⚠ 测试脚手架：给图表灌假数据（2026-09-25 加，**验完就删**）────────────────────
    // 缩放 / 拖动 / 分桶对齐 / 「数据更新不推视口」这一整套，三天改了五轮、一次都没在有数据
    // 的情况下跑过——手上只有云台能连，采集卡不在，空白图上什么也试不出来。
    // 删除办法：删这两个函数 + ChartDemoData.h + Workbench.qml 里那两个按钮 + CMakeLists 一行。
    // 全仓 grep "Demo" 一次找齐。
    Q_INVOKABLE void fillDemoData()
    {
        // **铭辰云台不灌**（2026-09-25）：它是唯一连得上的真设备，这一轮要在它身上实测「判到位换时间模型 +
        // 族层节拍删除」。假数据混进去就看不出真回显是什么样了（视强连不上，留着当空图对照）。
        ChartDemo::fillAngle(hub_.sqaf().angleChartObj());
        ChartDemo::fill2D(hub_.hfnl().hom2DChart(), HfnlConfig::homSpecDbin);
        ChartDemo::fill2D(hub_.hfnl().cdl2DChart(), HfnlConfig::cdlSpecDbin);
        ChartDemo::fillBarb(hub_.hfnl().homBarbChart(), HfnlConfig::homSpecDbin, HfnlConfig::homDBinDist);
        ChartDemo::fillBarb(hub_.hfnl().cdlBarbChart(), HfnlConfig::cdlSpecDbin, HfnlConfig::cdlDBinDist);
    }

    // 追加"最新一拍"——专门试**数据更新会不会把用户缩放 / 拖动后的视口推走**。
    Q_INVOKABLE void pushDemoData()
    {
        ChartDemo::pushAngle(hub_.sqaf().angleChartObj()); // 铭辰同上：不灌，跑真机
        ChartDemo::fill2D(hub_.hfnl().hom2DChart(), HfnlConfig::homSpecDbin); // 剖面图本来就是整帧换
        ChartDemo::fill2D(hub_.hfnl().cdl2DChart(), HfnlConfig::cdlSpecDbin);
        ChartDemo::pushBarb(hub_.hfnl().homBarbChart(), HfnlConfig::homSpecDbin, HfnlConfig::homDBinDist);
        ChartDemo::pushBarb(hub_.hfnl().cdlBarbChart(), HfnlConfig::cdlSpecDbin, HfnlConfig::cdlDBinDist);
    }

signals:
    void statusesChanged();
    void currentPageChanged();

private slots:
    // 现问全部设备的状态，重发一份 statuses，并让任务页也重扫一遍。
    // 三种时机：设备喊 statusChanged、切页、任务点开始 / 停止。**只作显示**——真正的判定仍是拿锁。
    void refresh()
    {
        statuses_.clear();
        for (const auto &row : devices_)
        {
            const DeviceBase &dev = row.first;
            statuses_ << QVariantMap{
                {QStringLiteral("state"), dev.isLocked() ? QStringLiteral("locked")
                                          : dev.isOpen() ? QStringLiteral("open")
                                                         : QStringLiteral("off")},
                {QStringLiteral("tip"), row.second + QStringLiteral(" · ") + dev.status()}};
        }
        // **statuses_ 与 pages_ 逐项对位**：下面这条的次序必须与构造体里入列的次序一致。
        statuses_ << QVariantMap{
            {QStringLiteral("state"), taskPage_.running() ? QStringLiteral("running") : QStringLiteral("off")},
            {QStringLiteral("tip"), QStringLiteral("采集任务 · ") +
                                        (taskPage_.running() ? QStringLiteral("运行中") : QStringLiteral("空闲"))}};
        emit statusesChanged();
        taskPage_.refreshStates();
    }

private:
    void addDevice(DeviceBase &device, const QString &name, const QString &sub)
    {
        QVariantList urls;
        for (const QUrl &url : device.sectionUrls())
            urls << url;
        pages_ << QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("device")},
            {QStringLiteral("name"), name},
            {QStringLiteral("sub"), sub},
            {QStringLiteral("page"), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/DevicePage.qml"))},
            {QStringLiteral("props"),
             QVariantMap{
                 {QStringLiteral("device"), QVariant::fromValue(static_cast<QObject *>(&device))},
                 {QStringLiteral("log"), QVariant::fromValue(const_cast<QObject *>(
                                             static_cast<const QObject *>(&device.log())))},
                 {QStringLiteral("sectionUrls"), urls},
                 {QStringLiteral("chartsQml"), device.chartsQml()}}}};
        devices_.emplace_back(device, name);
        // 状态的唯一入口（见类注）：哪台变了都重扫一遍。队列连接的理由同样在类注。
        connect(&device, &DeviceBase::statusChanged, this, &Workbench::refresh, Qt::QueuedConnection);
    }

    // **声明序 = 构造序，析构逆序**，这三样的次序是硬的：
    //   hub_      最先出生、最后死 —— 设备与它们的图表活得比页面长；
    //   taskPage_ 次之 —— 协程持设备引用，必须先于设备死；
    //   engine_   **最末声明 ⇒ 最先死** —— QML 树要在设备还活着的时候拆掉，
    //             否则页面里那些按名读设备属性的绑定会去碰已经没了的对象。
    DeviceHub hub_{this};
    TaskPage taskPage_;

    QVariantList pages_;    // 一次建好、此后恒定（见类注）
    QVariantList statuses_; // 每次重扫换一份
    int currentPage_ = 0;

    // 合集栏标签要显示哪台设备、叫什么（刷状态用）。
    std::vector<std::pair<std::reference_wrapper<DeviceBase>, QString>> devices_;

    QQmlApplicationEngine engine_; // 见上：声明在最末是刻意的
};
