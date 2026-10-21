#pragma once
#include <array>
#include <functional>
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
// 本类持设备装配根与三个具体任务，交出恒定的 pages 装配描述。
// 标签直接绑定每项的 statusSource；本类不保存运行状态或当前页，不中转状态通知。
// QML 契约见 Workbench.qml；TaskBase 自行维护任务收尾与进度。
//
// engine_ 最后声明、最先析构：QML 拆除自有图表后，业务设备再停止线程并销毁。
class Workbench final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList pages READ pages CONSTANT)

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
                {QStringLiteral("statusSource"), QVariant::fromValue(static_cast<QObject *>(&task))},
                {QStringLiteral("logSource"), QVariant::fromValue(static_cast<QObject *>(&task))},
                {QStringLiteral("viewTemplate"), task.viewTemplate().toVariantMap()},
                {QStringLiteral("sectionTemplates"), task.sectionTemplates()},
                {QStringLiteral("mainMinWidth"), 560},
                {QStringLiteral("mainMargin"), 12}};
        }

        engine_.setInitialProperties({{QStringLiteral("workbench"), QVariant::fromValue(this)}});
        engine_.load(QUrl(QStringLiteral("qrc:/qt/qml/Lidar/Workbench.qml")));
    }

    // QML 根窗口起没起来（main 据此决定要不要进事件循环）。
    [[nodiscard]] bool ready() const { return !engine_.rootObjects().isEmpty(); }

    [[nodiscard]] QVariantList pages() const { return pages_; }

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
            {QStringLiteral("statusSource"), QVariant::fromValue(static_cast<QObject *>(&device))},
            {QStringLiteral("logSource"), QVariant::fromValue(device.logSourceObject())},
            {QStringLiteral("sectionTemplates"), sections},
            {QStringLiteral("viewTemplate"), device.chartTemplate().toVariantMap()},
            {QStringLiteral("mainMinWidth"), 480},
            {QStringLiteral("mainMargin"), 0}};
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

    QQmlApplicationEngine engine_; // 见上：声明在最末是刻意的
};
