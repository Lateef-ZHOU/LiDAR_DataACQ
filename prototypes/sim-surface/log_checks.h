#pragma once
#include "Device/DAQ/Hfnl/HfnlDevice.h"
#include "Task/Fixed/FixedTask.h"
#include "Task/Cycle/CycleTask.h"
#include "Task/Snake/SnakeTask.h"
#include <QRegularExpression>
#include <QQmlComponent>
#include <QQuickItem>
#include <QtTest/QTest>
#include <memory>
#include <thread>

// 经真实公共信号和 LogSection 验证 UI 日志，不向生产组件添加测试属性。
template<class Check>
void checkLogging(QQmlEngine &engine, Check check)
{
    FixedTask task;
    CycleTask other;
    TaskBase *taskSource = &task, *otherSource = &other;
    check("tasks are their own distinct log sources", taskSource != otherSource);
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LogSection.qml")));
    const auto makePanel = [&](QObject *source) {
        return std::unique_ptr<QObject>(component.createWithInitialProperties({{"logSource", QVariant::fromValue(source)}}));
    };
    const auto textOf = [](QObject *panel) -> QString {
        if (panel)
            for (auto *child : panel->findChildren<QObject *>())
                if (child->inherits("QQuickTextArea")) return child->property("text").toString();
        return {};
    };
    Q_EMIT taskSource->logMessage(QStringLiteral("before component exists"));
    auto panel = makePanel(taskSource);
    auto peer = makePanel(otherSource);
    check("QML log panels instantiate with signal sources", panel && peer);
    if (!panel || !peer) { qWarning() << component.errors(); return; }
    check("new log panel has no C++ history replay", textOf(panel.get()).isEmpty());
    for (int i = 0; i < 60; ++i) Q_EMIT taskSource->logMessage(QStringLiteral("line-%1").arg(i));
    const auto lines = textOf(panel.get()).split('\n');
    check("QML retains latest fifty messages in order", lines.size() == 50
        && lines.front().endsWith("  line-10") && lines.back().endsWith("  line-59"));
    check("QML adds receive-time wall clock", QRegularExpression(QStringLiteral("^\\d{2}:\\d{2}:\\d{2}  line-10$"))
        .match(lines.front()).hasMatch());
    check("different pages keep separate log histories", textOf(peer.get()).isEmpty());
    auto *item = qobject_cast<QQuickItem *>(panel.get());
    if (item) item->setVisible(false);
    Q_EMIT taskSource->logMessage(QStringLiteral("隐藏页 <中文消息>"));
    check("hidden log panel receives plain text", item && textOf(panel.get()).endsWith(QStringLiteral("  隐藏页 <中文消息>")));

    // 任务操作与页面设置都直接发 TaskBase 信号；真实任务页只监听这个对象。
    QQmlComponent pageComponent(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Lidar/TaskPage.qml")));
    std::unique_ptr<QObject> taskView(pageComponent.createWithInitialProperties({{"task", QVariant::fromValue(&task)}, {"viewQml", task.viewQml()}, {"planQml", task.planQml()}}));
    check("production task page instantiates", taskView != nullptr);
    if (!taskView) { qWarning() << pageComponent.errors(); return; }
    task.stop();
    check("TaskBase signal reaches both task panels exactly once", textOf(panel.get()).count(QStringLiteral("没有在跑的任务")) == 1
        && textOf(taskView.get()).count(QStringLiteral("没有在跑的任务")) == 1);
    task.start({0.0}, 60.0);
    check("task page validation logs through TaskBase", textOf(taskView.get()).endsWith(QStringLiteral("没有可选的云台")));
    task.setProperty("save", true);
    check("task settings use the same QML history", textOf(panel.get()).endsWith(QStringLiteral("保存数据到本地：已勾选"))
        && textOf(taskView.get()).endsWith(QStringLiteral("保存数据到本地：已勾选")));
    bool angleEdited = false;
    for (auto *child : taskView->findChildren<QObject *>())
        if (child->property("azimuths").isValid() && child->property("task").value<QObject *>() == &task)
            angleEdited = QMetaObject::invokeMethod(child, "setElevation", Q_ARG(double, 42.0));
    check("QML plan edits world elevation", angleEdited);
    task.setProperty("settle", task.property("settle").toInt() + 1);
    task.setProperty("accum", task.property("accum").toInt() + 1);
    task.setProperty("saveDir", QUrl(QStringLiteral("https://example.invalid/")));
    const auto taskText = textOf(taskView.get());
    check("angle timing and save path messages reach actual task page", taskText.contains(QStringLiteral("世界高度角：42.00°"))
        && taskText.contains(QStringLiteral("停稳等待")) && taskText.contains(QStringLiteral("累积时间"))
        && taskText.endsWith(QStringLiteral("选中的不是本机目录，保存目录未改")));
    taskView.reset();
    QCoreApplication::processEvents();
    task.stop();
    check("destroying QML task page leaves its C++ task alive", textOf(panel.get()).endsWith(QStringLiteral("没有在跑的任务")));
    panel->setProperty("logSource", QVariant::fromValue(otherSource));
    check("changing log source clears previous page history", textOf(panel.get()).isEmpty());
    Q_EMIT taskSource->logMessage(QStringLiteral("old source"));
    Q_EMIT otherSource->logMessage(QStringLiteral("new source"));
    check("retargeted panel listens only to new source", textOf(panel.get()).endsWith("  new source")
        && !textOf(panel.get()).contains("old source"));

    // 网卡设置、设备业务与工作线程都使用现有 Handle 的同一个信号。
    HfnlDevice device;
    auto devicePanel = makePanel(device.logSourceObject());
    auto *net = qobject_cast<PcapNetworkCard *>(device.netCard());
    check("device panel and network settings source exist", devicePanel && net);
    if (!devicePanel || !net) return;
    net->setHostPort(net->hostPort() + 1);
    check("network setting signal reaches device panel", !textOf(devicePanel.get()).isEmpty());
    device.setAccum(device.accum() + 1);
    check("GUI device log reaches QML synchronously without self relay",
        textOf(devicePanel.get()).contains(QStringLiteral("累积时间")));
    const auto fromWorker = [&](QObject *source, const QString &message) {
        bool invoked = false;
        std::jthread worker([&] {
            invoked = QMetaObject::invokeMethod(source, "logMessage", Qt::DirectConnection, Q_ARG(QString, message));
        });
        worker.join();
        return invoked;
    };
    const QString beforeWorker = textOf(devicePanel.get());
    check("worker emits the Handle signal directly", fromWorker(device.logSourceObject(), QStringLiteral("worker message")));
    check("worker does not execute LogSection before GUI event delivery", textOf(devicePanel.get()) == beforeWorker);
    check("actual LogSection receives worker message through Qt", QTest::qWaitFor([&] {
        return textOf(devicePanel.get()).endsWith("  worker message");
    }));
    // 删除页时还有设备日志等待主线程递送；旧页自动断开，新页没有残留缓存。
    check("worker queues a message before panel destruction", fromWorker(device.logSourceObject(), QStringLiteral("pending message")));
    devicePanel.reset();
    QCoreApplication::processEvents();
    devicePanel = makePanel(device.logSourceObject());
    check("destroyed log panel disconnects and recreated panel starts empty", devicePanel && textOf(devicePanel.get()).isEmpty());
    // 先销毁源、再销毁 QML 也须由 QObject 自动断开。
    auto shortSource = std::make_unique<HfnlDevice>();
    auto orphan = makePanel(shortSource->logSourceObject());
    check("worker queues a message before Handle destruction", fromWorker(shortSource->logSourceObject(), QStringLiteral("orphan message")));
    shortSource.reset();
    QCoreApplication::processEvents();
    check("log signal source may be destroyed before panel", orphan && textOf(orphan.get()).isEmpty());

    // 任务本身就是日志源，排队消息不能碰到已销毁的对象。
    auto shortTask = std::make_unique<FixedTask>();
    auto taskOrphan = makePanel(shortTask.get());
    check("worker queues a message before TaskBase destruction", fromWorker(shortTask.get(), QStringLiteral("pending task message")));
    shortTask.reset();
    QCoreApplication::processEvents();
    check("TaskBase may be destroyed before its QML log panel", taskOrphan && textOf(taskOrphan.get()).isEmpty());
}
