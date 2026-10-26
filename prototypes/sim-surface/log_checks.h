#include "device_views.h"
#pragma once
#include "../surface_test_access.h"
#include "Device/DAQ/Hfnl/HfnlDevice.h"
#include "Device/GMB/Mczt/McztDevice.h"
#include "Device/GMB/Sim/SimGimbalDevice.h"
#include "Device/GMB/Sqaf/SqafDevice.h"
#include "Task/Fixed/FixedTask.h"
#include "Task/Cycle/CycleTask.h"
#include "Task/Snake/SnakeTask.h"
#include <QMetaProperty>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <concepts>
#include <limits>
#include <memory>
#include <thread>
#include <type_traits>

// 从真实 QML 提交速度，再用角度回报的斜率检查电机；不开放模拟器内部状态给测试。
template<class Check>
void checkSimGimbalSpeeds(QQmlEngine &engine, Check check)
{
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbal/SimGimbalModule.qml")));
    std::unique_ptr<QObject> module(component.create());
    auto *gimbal = module ? module->findChild<SimGimbalDevice *>() : nullptr;
    check("Sim speed settings have a real QML owner", gimbal != nullptr);
    if (!gimbal) { qWarning() << component.errors(); return; }
    const auto control = ProbeViews::sections(*gimbal).at(2);
    QQmlComponent controlsComponent(&engine, control.source);
    std::unique_ptr<QObject> controls(controlsComponent.createWithInitialProperties(control.properties));
    const auto connection = ProbeViews::sections(*gimbal).at(0);
    QQmlComponent connectionComponent(&engine, connection.source);
    std::unique_ptr<QObject> connectionView(connectionComponent.createWithInitialProperties(connection.properties));
    check("Sim connection and controls share the QML settings", controls && connectionView
          && controls->property("settings").value<QObject *>() == module.get()
          && connectionView->property("settings").value<QObject *>() == module.get());
    if (!controls || !connectionView) return;
    QList<QObject *> fields;
    for (auto *child : controls->findChildren<QObject *>())
        if (child->metaObject()->indexOfSignal("committed(double)") >= 0) fields.append(child);
    check("Sim speed defaults and ranges are creation values", fields.size() == 2
          && module->property("panSpeed") == 30.0 && module->property("tiltSpeed") == 20.0
          && fields[0]->property("from") == 0.1 && fields[0]->property("to") == 120.0
          && fields[1]->property("stepSize") == 0.1);
    if (fields.size() != 2) return;
    check("Sim backend exposes commands without editable speed state or old open",
          gimbal->metaObject()->indexOfProperty("panSpeed") == -1
          && gimbal->metaObject()->indexOfProperty("tiltSpeed") == -1
          && gimbal->metaObject()->indexOfProperty("speedStep") == -1
          && gimbal->metaObject()->indexOfMethod("open()") == -1
          && gimbal->metaObject()->indexOfMethod("setSpeeds(double,double)") >= 0);
    const auto submit = [&](int axis, double value) {
        return QMetaObject::invokeMethod(fields[axis], "committed", Q_ARG(double, value));
    };
    const auto connectButton = [&] {
        for (auto *child : connectionView->findChildren<QObject *>())
            if (child->property("text") == QStringLiteral("连接")
                && child->metaObject()->indexOfSignal("clicked()") >= 0)
                return QMetaObject::invokeMethod(child, "clicked");
        return false;
    };
    QSignalSpy logs(module.get(), SIGNAL(logMessage(QString)));
    QSignalSpy positions(gimbal, &SimGimbalDevice::anglesReady);
    const auto measure = [&](double pan, double tilt) {
        QTest::qWait(80); // 排空之前的角度投递，让取样窗口只覆盖最新速度。
        positions.clear();
        QTest::qWait(180);
        if (positions.size() < 3) return false;
        const auto &a = positions.first(), &b = positions.last();
        const double seconds = std::chrono::duration<double>(b[0].value<RxTime>() - a[0].value<RxTime>()).count();
        return seconds > 0 && qAbs((b[1].toDouble() - a[1].toDouble()) / seconds - pan) < 0.15
            && qAbs((b[2].toDouble() - a[2].toDouble()) / seconds - tilt) < 0.15;
    };
    check("offline Sim edits only change QML inputs", submit(0, 7.8) && submit(1, 9.1)
          && !gimbal->device().isOpen() && module->property("panSpeed") == 7.8 && module->property("tiltSpeed") == 9.1);
    // 不泵 GUI 队列：连接通知尚未被 QML 接收，期间连续编辑两轴。
    check("Sim connection accepts explicit QML values", connectButton());
    check("edits before connection notification are retained", !module->property("isOpen").toBool()
          && submit(0, 12.3) && submit(1, 23.4));
    check("connection notification synchronizes latest speed pair",
          QTest::qWaitFor([&] { return module->property("isOpen").toBool(); })
          && gimbal->issueGoTo(170, 85, {}) && measure(12.3, 23.4));
    logs.clear();
    check("online single-axis edit keeps other axis and logs once", submit(0, 6.7)
          && module->property("panSpeed") == 6.7 && module->property("tiltSpeed") == 23.4
          && logs.size() == 1 && measure(6.7, 23.4));
    const auto lock = std::make_shared<DeviceLock>(QStringLiteral("speed probe"));
    check("occupied Sim edit preserves QML values and motor limits", gimbal->device().tryLock(lock)
          && submit(0, 45.0) && submit(1, 50.0)
          && module->property("panSpeed") == 6.7 && module->property("tiltSpeed") == 23.4
          && !gimbal->setSpeeds(45.0, 50.0) && measure(6.7, 23.4));
    gimbal->device().releaseLock(lock);
    const double beforePan = positions.last()[1].toDouble();
    check("repeated connect neither resets pose nor changes live speeds", connectButton()
          && measure(6.7, 23.4) && positions.first()[1].toDouble() > beforePan);
    check("invalid speed values fail without changing motor limits",
          !gimbal->setSpeeds(std::numeric_limits<double>::quiet_NaN(), 20.0)
          && !gimbal->open(30.0, std::numeric_limits<double>::infinity()) && measure(6.7, 23.4));
    {
        // 制造界面尚未获知断开的真实失败窗口；执行原有 QML 提交处理器。
        const QSignalBlocker block(&gimbal->device());
        gimbal->close();
        QCoreApplication::processEvents();
        logs.clear();
        check("failed send preserves accepted QML speed and reports only failure",
              module->property("isOpen").toBool() && !gimbal->device().isOpen() && submit(0, 33.0)
              && module->property("panSpeed") == 6.7 && logs.size() == 1
              && logs.first()[0].toString().contains(QStringLiteral("设备未连接")));
    }
    Q_EMIT gimbal->device().statusChanged();
    check("reconnection uses the current QML speed pair", connectButton()
          && QTest::qWaitFor([&] { return module->property("isOpen").toBool(); })
          && gimbal->issueGoTo(170, 85, {}) && measure(6.7, 23.4));
    check("C++ speed normalization clamps finite extremes before rounding",
          gimbal->setSpeeds(-1.0, std::numeric_limits<double>::max()) && measure(0.1, 120.0));
    gimbal->close();
    QCoreApplication::processEvents();
    std::unique_ptr<QObject> rebuilt(controlsComponent.createWithInitialProperties(control.properties));
    check("rebuilding controls keeps the module settings", rebuilt
          && module->property("panSpeed") == 6.7 && module->property("tiltSpeed") == 23.4);
    {
        // 在连接通知前由测试抢锁，强制首次对齐失败，检查不会留下限速未对齐的运行连接。
        const QSignalBlocker block(&gimbal->device());
        check("initial sync failure fixture holds a real lock before notification", connectButton()
              && QTest::qWaitFor([&] { return gimbal->device().isOpen(); })
              && gimbal->device().tryLock(lock));
        QCoreApplication::processEvents();
    }
    Q_EMIT gimbal->device().statusChanged();
    check("failed initial synchronization closes the connection and releases its lock",
          QTest::qWaitFor([&] { return !module->property("isOpen").toBool() && !gimbal->device().isLocked(); })
          && !gimbal->device().isOpen() && module->property("panSpeed") == 6.7);
}

// 经真实公共信号和 LogSection 验证 UI 日志，不向生产组件添加测试属性。
template<class Check>
void checkLogging(QQmlEngine &engine, Check check)
{
    FixedTask task(nullptr);
    CycleTask other(nullptr);
    TaskBase *taskSource = &task, *otherSource = &other;
    check("tasks are their own distinct log sources", taskSource != otherSource);
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Lidar/UI/LogSection.qml")));
    const auto makePanel = [&](QObject *source) {
        return std::unique_ptr<QObject>(component.createWithInitialProperties({{"logSource", QVariant::fromValue(source)}}));
    };
    const auto textOf = [](QObject *panel) -> QString {
        if (panel)
            for (auto *child : panel->findChildren<QObject *>())
                if (child->inherits("QQuickTextArea")) return child->property("text").toString();
        return {};
    };
    const auto activate = [](QObject *view, const QString &text, const char *signal = "clicked") {
        for (auto *item : view->findChildren<QObject *>())
            if (item->property("text") == text && item->metaObject()->indexOfSignal("clicked()") >= 0)
                return QMetaObject::invokeMethod(item, signal);
        return false;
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

    // 实际任务官邸汇总后端运行日志和 QML 设置日志，公共页只接模块信号。
    QQmlComponent pageComponent(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Lidar/FixedTask/FixedTaskModule.qml")));
    QSignalSpy creationWarnings(&engine, &QQmlEngine::warnings);
    std::unique_ptr<QObject> taskView(pageComponent.createWithInitialProperties(
        {{"gimbals", QVariant::fromValue(QList<GMBDeviceBase *>{})}, {"cards", QVariant::fromValue(QList<DAQDeviceBase *>{})}}));
    check("task logging fixture creates every required section without QML warnings", creationWarnings.isEmpty());
    check("production task page instantiates", taskView != nullptr);
    if (!taskView) { qWarning() << pageComponent.errors(); return; }
    auto *ownedTask = taskView->findChild<TaskBase *>();
    check("task module owns its runtime", ownedTask != nullptr);
    if (!ownedTask) return;
    ownedTask->stop();
    check("TaskBase signal reaches its QML module panel exactly once",
          textOf(taskView.get()).count(QStringLiteral("没有在跑的任务")) == 1);
    bool started = true;
    QMetaObject::invokeMethod(taskView.get(), "start", Q_RETURN_ARG(bool, started),
        Q_ARG(QVariant, QVariant::fromValue(QList<double>{0.0})), Q_ARG(QVariant, QVariant(60.0)));
    check("task page validation logs through its backend", !started
          && textOf(taskView.get()).endsWith(QStringLiteral("没有可用的已登记云台")));
    bool angleEdited = false, saveEdited = false;
    if (auto *taskPage = qobject_cast<QQuickItem *>(taskView.get()))
        for (auto *child : visualItems<QQuickItem>(taskPage)) {
            if (child->property("azimuths").isValid() && child->property("task").value<QObject *>() == ownedTask)
                angleEdited = QMetaObject::invokeMethod(child, "setElevation", Q_ARG(double, 42.0));
            if (child->property("text") == QStringLiteral("保存数据到本地")
                && child->metaObject()->indexOfSignal("committed(bool)") >= 0)
                saveEdited = QMetaObject::invokeMethod(child, "committed", Q_ARG(bool, true));
            if (child->property("label") == QStringLiteral("停稳等待（s）")
                || child->property("label") == QStringLiteral("累积时间（s，各卡）"))
                for (auto *field : visualItems<QQuickItem>(child))
                    if (field->property("minimum").isValid() && field->property("value").isValid())
                        QMetaObject::invokeMethod(field, "committed", Q_ARG(QVariant, QVariant(field->property("value").toInt() + 1)));
        }
    const auto taskText = textOf(taskView.get());
    check("QML plan and setting logs reach the same module history", angleEdited && saveEdited
          && taskText.contains(QStringLiteral("世界高度角：42.00°"))
          && taskText.contains(QStringLiteral("保存数据到本地：已勾选"))
          && taskText.contains(QStringLiteral("停稳等待")) && taskText.contains(QStringLiteral("累积时间")));
    QPointer<TaskBase> ownedRuntime(ownedTask);
    taskView.reset();
    QCoreApplication::processEvents();
    check("destroying task QML owner releases its own C++ runtime", ownedRuntime.isNull());
    task.stop();
    check("destroying another task module does not affect an independent log source", textOf(panel.get()).endsWith(QStringLiteral("没有在跑的任务")));
    panel->setProperty("logSource", QVariant::fromValue(otherSource));
    check("changing log source clears previous page history", textOf(panel.get()).isEmpty());
    Q_EMIT taskSource->logMessage(QStringLiteral("old source"));
    Q_EMIT otherSource->logMessage(QStringLiteral("new source"));
    check("retargeted panel listens only to new source", textOf(panel.get()).endsWith("  new source")
        && !textOf(panel.get()).contains("old source"));

    // 后端失败日志与工作线程日志共用 Handle 信号；表单日志另由实际 QML 官邸验证。
    HfnlDevice device{nullptr};
    auto devicePanel = makePanel(device.device().logSourceObject());
    check("device log panel exists", bool(devicePanel));
    if (!devicePanel) return;
    device.startTest(1, true, QUrl(QStringLiteral("https://example.invalid/")));
    check("GUI device log reaches QML synchronously without self relay",
        textOf(devicePanel.get()).contains(QStringLiteral("选中的不是本机目录，未启动采集")));
    const auto fromWorker = [&](QObject *source, const QString &message) {
        bool invoked = false;
        std::jthread worker([&] {
            invoked = QMetaObject::invokeMethod(source, "logMessage", Qt::DirectConnection, Q_ARG(QString, message));
        });
        worker.join();
        return invoked;
    };
    const QString beforeWorker = textOf(devicePanel.get());
    check("worker emits the Handle signal directly", fromWorker(device.device().logSourceObject(), QStringLiteral("worker message")));
    check("worker does not execute LogSection before GUI event delivery", textOf(devicePanel.get()) == beforeWorker);
    check("actual LogSection receives worker message through Qt", QTest::qWaitFor([&] {
        return textOf(devicePanel.get()).endsWith("  worker message");
    }));
    // 删除页时还有设备日志等待主线程递送；旧页自动断开，新页没有残留缓存。
    check("worker queues a message before panel destruction", fromWorker(device.device().logSourceObject(), QStringLiteral("pending message")));
    devicePanel.reset();
    QCoreApplication::processEvents();
    devicePanel = makePanel(device.device().logSourceObject());
    check("destroyed log panel disconnects and recreated panel starts empty", devicePanel && textOf(devicePanel.get()).isEmpty());
    // 先销毁源、再销毁 QML 也须由 QObject 自动断开。
    auto shortSource = std::make_unique<HfnlDevice>(nullptr);
    auto orphan = makePanel(shortSource->device().logSourceObject());
    check("worker queues a message before Handle destruction", fromWorker(shortSource->device().logSourceObject(), QStringLiteral("orphan message")));
    shortSource.reset();
    QCoreApplication::processEvents();
    check("log signal source may be destroyed before panel", orphan && textOf(orphan.get()).isEmpty());

    // 任务本身就是日志源，排队消息不能碰到已销毁的对象。
    auto shortTask = std::make_unique<FixedTask>(nullptr);
    auto taskOrphan = makePanel(shortTask.get());
    check("worker queues a message before TaskBase destruction", fromWorker(shortTask.get(), QStringLiteral("pending task message")));
    shortTask.reset();
    QCoreApplication::processEvents();
    check("TaskBase may be destroyed before its QML log panel", taskOrphan && textOf(taskOrphan.get()).isEmpty());

    // 通过真实标定页面验证：C++ 返回结果并报告失败，QML 只记录成功操作。
    const auto mountingPage = [&](auto &gimbal) {
        using Gimbal = std::remove_cvref_t<decltype(gimbal)>;
        QSignalSpy mountingSignal(&gimbal, &Gimbal::mountingChanged);
        auto mountingPanel = makePanel(gimbal.parent());
        const auto positioning = ProbeViews::sections(gimbal).at(1);
        QQmlComponent mountingComponent(&engine, positioning.source);
        std::unique_ptr<QObject> view(mountingComponent.createWithInitialProperties(positioning.properties));
        check("mounting page and log panel instantiate for each gimbal", mountingPanel && view);
        if (!mountingPanel || !view) { qWarning() << mountingComponent.errors(); return; }
        check("gimbal travel is no longer exposed as device properties",
              gimbal.metaObject()->indexOfProperty("panMin") == -1
              && gimbal.metaObject()->indexOfProperty("panMax") == -1
              && gimbal.metaObject()->indexOfProperty("tiltMin") == -1
              && gimbal.metaObject()->indexOfProperty("tiltMax") == -1);
        const double tiltMin = std::same_as<Gimbal, McztDevice> ? -2.0 : 0.0;
        const double tiltMax = std::same_as<Gimbal, McztDevice> ? 92.0 : 90.0;
        check("positioning template owns the correct model limits",
              view->property("panMin") == 0.0 && view->property("panMax") == 360.0
              && view->property("tiltMin") == tiltMin && view->property("tiltMax") == tiltMax);
        const auto query = [&](const double pan, const double tilt, const bool expected) {
            bool reachable = !expected;
            return QMetaObject::invokeMethod(&gimbal, "withinTravel", Q_RETURN_ARG(bool, reachable),
                                            Q_ARG(double, pan), Q_ARG(double, tilt)) && reachable == expected;
        };
        check("QML travel query accepts inclusive model boundaries",
              query(0.0, tiltMin, true) && query(360.0, tiltMax, true) && query(180.0, 45.0, true));
        check("QML travel query rejects outside and nonfinite angles without normalizing",
              query(-0.01, 45.0, false) && query(360.01, 45.0, false)
              && query(180.0, tiltMin - 0.01, false) && query(180.0, tiltMax + 0.01, false)
              && query(std::numeric_limits<double>::quiet_NaN(), 45.0, false)
              && query(180.0, std::numeric_limits<double>::infinity(), false));
        check("travel queries do not connect lock run or log",
              !gimbal.device().isOpen() && !gimbal.device().isLocked() && textOf(mountingPanel.get()).isEmpty());
        check("old mounting relay and scalar properties are absent",
              gimbal.metaObject()->indexOfMethod("onApplyMounting(double,double,double)") == -1
              && gimbal.metaObject()->indexOfProperty("mountAzimuth") == -1
              && gimbal.metaObject()->indexOfProperty("mountElevation") == -1
              && gimbal.metaObject()->indexOfProperty("mountRoll") == -1);
        bool accepted = false;
        check("QML-visible mounting entry returns the actual write result",
              QMetaObject::invokeMethod(&gimbal, "setMounting", Q_RETURN_ARG(bool, accepted),
                                        Q_ARG(double, 10.0), Q_ARG(double, 20.0), Q_ARG(double, 30.0))
              && accepted && gimbal.mounting().azimuth() == 10 && gimbal.mounting().elevation() == 20
              && gimbal.mounting().roll() == 30 && textOf(mountingPanel.get()).isEmpty()
              && mountingSignal.count() == 1);
        const char *speedName = std::same_as<Gimbal, SqafDevice> ? "hSpeed" : "panSpeed";
        QObject *speedOwner = gimbal.parent();
        const auto speedProperty = speedOwner->metaObject()->property(speedOwner->metaObject()->indexOfProperty(speedName));
        QSignalSpy speedSignal(speedOwner, speedProperty.notifySignal());
        const auto oldSpeed = speedOwner->property(speedName);
        check("speed changes notify their own field without a mounting notification",
              speedOwner->setProperty(speedName, oldSpeed.toDouble() > 1 ? oldSpeed.toDouble() - 1 : oldSpeed.toDouble() + 1)
              && speedSignal.count() == 1 && mountingSignal.count() == 1);
        speedOwner->setProperty(speedName, oldSpeed);
        auto *context = QQmlEngine::contextForObject(view.get());
        auto *mount = context ? context->objectForName(QStringLiteral("mount")) : nullptr;
        auto *azimuth = context ? context->objectForName(QStringLiteral("az")) : nullptr;
        auto *elevation = context ? context->objectForName(QStringLiteral("el")) : nullptr;
        auto *roll = context ? context->objectForName(QStringLiteral("roll")) : nullptr;
        check("real mounting input controls are available", mount && azimuth && elevation && roll);
        if (!mount || !azimuth || !elevation || !roll) return;
        azimuth->setProperty("value", 11.5);
        elevation->setProperty("value", 22.25);
        roll->setProperty("value", -33.75);
        check("QML submits all three mounting angles", QMetaObject::invokeMethod(mount, "apply")
              && gimbal.mounting().azimuth() == 11.5 && gimbal.mounting().elevation() == 22.25
              && gimbal.mounting().roll() == -33.75 && mountingSignal.count() == 2);
        check("QML emits exactly one formatted mounting success",
              textOf(mountingPanel.get()).count(QStringLiteral("安装标定已设定")) == 1
              && textOf(mountingPanel.get()).endsWith(QStringLiteral("安装标定已设定：方位 11.50°，高度 22.25°，横滚 -33.75°")));
        const auto firstMount = mountingSignal.at(0).at(0).value<WorldModel>();
        check("mounting signal carries a complete value independent of later writes",
              firstMount.azimuth() == 10 && firstMount.elevation() == 20 && firstMount.roll() == 30
              && mountingSignal.at(1).at(0).value<WorldModel>().roll() == -33.75);

        auto *targetPan = context->objectForName(QStringLiteral("tPan"));
        auto *targetTilt = context->objectForName(QStringLiteral("tTilt"));
        auto *targetAz = context->objectForName(QStringLiteral("tAz"));
        auto *targetEl = context->objectForName(QStringLiteral("tEl"));
        check("production positioning fields are available", targetPan && targetTilt && targetAz && targetEl);
        if (!targetPan || !targetTilt || !targetAz || !targetEl) return;
        check("positioning fields consume template limits and initial values",
              targetPan->property("minimum") == 0.0 && targetPan->property("maximum") == 360.0
              && targetPan->property("value") == 0.0 && targetTilt->property("minimum") == tiltMin
              && targetTilt->property("maximum") == tiltMax && targetTilt->property("value") == tiltMin);
        check("obsolete manual positioning relays are absent",
              gimbal.metaObject()->indexOfMethod("onGoWorld(double,double)") == -1
              && gimbal.metaObject()->indexOfMethod("onGoGimbal(double,double)") == -1
              && gimbal.metaObject()->indexOfMethod("onStopMotion()") == -1);
        targetPan->setProperty("value", 10.0);
        targetTilt->setProperty("value", 20.0);
        check("offline QML positioning reports one lower failure without success",
              activate(view.get(), QStringLiteral("前往云台角"))
              && textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发")) == 1
              && !textOf(mountingPanel.get()).contains(QStringLiteral("已下发：")));
        targetTilt->setProperty("value", 120.0);
        check("QML out-of-travel positioning stops at the model guard",
              activate(view.get(), QStringLiteral("前往云台角"))
              && textOf(mountingPanel.get()).count(QStringLiteral("超出")) == 1
              && textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发")) == 1
              && !textOf(mountingPanel.get()).contains(QStringLiteral("已下发：")));
        targetTilt->setProperty("value", 20.0);
        const auto worldTarget = gimbal.worldOf(PanTiltModel(30, 25));
        targetAz->setProperty("value", worldTarget.azimuth());
        targetEl->setProperty("value", worldTarget.elevation());
        check("offline world positioning uses the same send failure without premature success",
              activate(view.get(), QStringLiteral("前往世界角"))
              && textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发")) == 2
              && !textOf(mountingPanel.get()).contains(QStringLiteral("已下发：")));
        check("offline stop forwards failure once",
              activate(view.get(), QStringLiteral("立即停止"))
              && textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发")) == 3
              && !textOf(mountingPanel.get()).contains(QStringLiteral("已下发：")));

        if constexpr (!std::same_as<std::remove_cvref_t<decltype(gimbal)>, SimGimbalDevice>)
        {
            const auto control = ProbeViews::sections(gimbal).at(2);
            QQmlComponent controlComponent(&engine, control.source);
            std::unique_ptr<QObject> controls(controlComponent.createWithInitialProperties(control.properties));
            check("production hardware control page instantiates offline", controls != nullptr);
            if (controls)
            {
                if constexpr (std::same_as<Gimbal, McztDevice>)
                {
                    auto *controlContext = QQmlEngine::contextForObject(controls.get());
                    auto *panFrom = controlContext->objectForName(QStringLiteral("panFrom"));
                    auto *panTo = controlContext->objectForName(QStringLiteral("panTo"));
                    auto *tiltLo = controlContext->objectForName(QStringLiteral("tiltLo"));
                    auto *tiltHi = controlContext->objectForName(QStringLiteral("tiltHi"));
                    check("scan inputs use model limits and preserve coupled tilt bounds",
                          panFrom && panTo && tiltLo && tiltHi
                          && panFrom->property("minimum") == 0.0 && panTo->property("maximum") == 360.0
                          && tiltLo->property("minimum") == tiltMin && tiltHi->property("maximum") == tiltMax
                          && tiltLo->property("maximum") == tiltHi->property("value")
                          && tiltHi->property("minimum") == tiltLo->property("value"));
                    auto *settings = gimbal.parent();
                    QList<QObject *> speedFields;
                    for (auto *candidate : controls->findChildren<QObject *>())
                        if (candidate->metaObject()->indexOfSignal("committed(double)") >= 0
                            && candidate->property("stepSize").toDouble() == 0.1)
                            speedFields.append(candidate);
                    check("Mczt speed ranges and defaults are creation values, backend has no speed state",
                          settings->property("panSpeed").toDouble() == 40.0
                          && settings->property("tiltSpeed").toDouble() == 2.0
                          && speedFields.size() == 2
                          && gimbal.metaObject()->indexOfProperty("panSpeed") == -1
                          && gimbal.metaObject()->indexOfProperty("tiltSpeed") == -1
                          && gimbal.metaObject()->indexOfMethod("setPanSpeed(double)") == -1);
                    if (speedFields.size() == 2)
                    {
                        for (auto *field : speedFields)
                        {
                            const bool pan = field->property("to").toDouble() == 40.0;
                            const char *name = pan ? "panSpeed" : "tiltSpeed";
                            const double value = pan ? 12.3 : 1.2;
                            check("actual Mczt slider submission updates QML owner", QMetaObject::invokeMethod(
                                field, "committed", Q_ARG(double, value)) && settings->property(name).toDouble() == value);
                            // 真实硬件保持离线；仅替换模块的占用输入，执行原生产提交处理器。
                            settings->setProperty("testOccupied", true);
                            check("occupied Mczt submission preserves accepted setting", QMetaObject::invokeMethod(
                                field, "committed", Q_ARG(double, value + 0.1)) && settings->property(name).toDouble() == value);
                            settings->setProperty("testOccupied", false);
                        }
                        std::unique_ptr<QObject> rebuilt(controlComponent.createWithInitialProperties(control.properties));
                        check("recreated Mczt controls keep module speed settings", rebuilt
                              && settings->property("panSpeed").toDouble() == 12.3
                              && settings->property("tiltSpeed").toDouble() == 1.2);
                    }
                }
                const QStringList actions = std::same_as<std::remove_cvref_t<decltype(gimbal)>, SqafDevice>
                    ? QStringList{QStringLiteral("↖"), QStringLiteral("↑"), QStringLiteral("↗"), QStringLiteral("←"),
                                  QStringLiteral("→"), QStringLiteral("↙"), QStringLiteral("↓"), QStringLiteral("↘"),
                                  QStringLiteral("设置预置位"), QStringLiteral("调用预置位"), QStringLiteral("开启自检"),
                                  QStringLiteral("关闭自检"), QStringLiteral("角度实时回传"), QStringLiteral("角度手动查询"),
                                  QStringLiteral("查询水平角"), QStringLiteral("查询俯仰角")}
                    : QStringList{QStringLiteral("水平扇扫"), QStringLiteral("俯仰扇扫"),
                                  QStringLiteral("水平循环"), QStringLiteral("立即停止")};
                for (const auto &label : actions)
                {
                    const auto before = textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发"));
                    const auto signal = label.size() == 1 ? "pressed" : "clicked";
                    const auto name = QStringLiteral("offline hardware action logs exactly once: %1").arg(label).toUtf8();
                    check(name.constData(), activate(controls.get(), label, signal)
                          && textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发")) == before + 1
                          && !textOf(mountingPanel.get()).contains(QStringLiteral("已下发：")));
                }
            }
        }
        if constexpr (std::same_as<std::remove_cvref_t<decltype(gimbal)>, SimGimbalDevice>)
        {
            gimbal.open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
            const auto owner = std::make_shared<DeviceLock>(QStringLiteral("mounting log probe"));
            check("virtual mounting guard acquires a real device lock",
                  QTest::qWaitFor([&] { return gimbal.parent()->property("isOpen").toBool(); }) && gimbal.device().tryLock(owner));
            const auto refusedBefore = textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发"));
            check("locked QML positioning reports only one admission refusal",
                  activate(view.get(), QStringLiteral("前往世界角"))
                  && textOf(mountingPanel.get()).count(QStringLiteral("设备未连接或正被占用，指令未下发")) == refusedBefore + 1
                  && !textOf(mountingPanel.get()).contains(QStringLiteral("已下发：")));
            azimuth->setProperty("value", 45.0);
            check("QML mounting rejection leaves installed state unchanged", QMetaObject::invokeMethod(mount, "apply")
                  && gimbal.mounting().azimuth() == 11.5 && gimbal.mounting().elevation() == 22.25
                  && gimbal.mounting().roll() == -33.75 && mountingSignal.count() == 2);
            check("rejection logs once below QML without a false success",
                  textOf(mountingPanel.get()).count(QStringLiteral("设备正被占用，安装标定未写入")) == 1
                  && textOf(mountingPanel.get()).count(QStringLiteral("安装标定已设定")) == 1);
            gimbal.device().releaseLock(owner);
            check("mounting can be submitted again after lock release", QMetaObject::invokeMethod(mount, "apply")
                  && gimbal.mounting().azimuth() == 45.0 && mountingSignal.count() == 3
                  && textOf(mountingPanel.get()).count(QStringLiteral("安装标定已设定")) == 2);
            const auto successCount = [&] { return textOf(mountingPanel.get()).count(QStringLiteral("已下发：")); };
            check("direct C++ positioning and stop stay silent on success",
                  gimbal.issueGoTo(10, 20, {}) && gimbal.issueStop() && successCount() == 0);
            check("QML gimbal positioning emits one success after submission",
                  activate(view.get(), QStringLiteral("前往云台角")) && successCount() == 1
                  && textOf(mountingPanel.get()).endsWith(QStringLiteral("已下发：前往云台角（水平 10.00°，俯仰 20.00°）")));
            const auto revisedWorld = gimbal.worldOf(PanTiltModel(30, 25));
            targetAz->setProperty("value", revisedWorld.azimuth());
            targetEl->setProperty("value", revisedWorld.elevation());
            check("QML world positioning emits one success with both coordinate systems",
                  activate(view.get(), QStringLiteral("前往世界角")) && successCount() == 2
                  && textOf(mountingPanel.get()).endsWith(QStringLiteral(" → 云台（水平 30.00°，俯仰 25.00°）")));
            QSignalSpy positions(&gimbal, &SimGimbalDevice::anglesReady);
            check("world-button command reaches the correctly converted motor target",
                  QTest::qWaitFor([&] {
                      if (positions.isEmpty()) return false;
                      return qAbs(positions.last()[1].toDouble() - 30) < 0.01
                          && qAbs(positions.last()[2].toDouble() - 25) < 0.01;
                  }));
            check("QML stop emits exactly one success",
                  activate(view.get(), QStringLiteral("立即停止")) && successCount() == 3
                  && textOf(mountingPanel.get()).endsWith(QStringLiteral("已下发：停止")));
            gimbal.close();
        }
        // 故意只发不同载荷、不改设备：确认页面消费的是通知值，而非随后回读设备。
        const auto installed = gimbal.mounting();
        Q_EMIT gimbal.mountingChanged(WorldModel(123, -45, 67));
        check("mounting controls use the signal payload without reading device state",
              azimuth->property("value").toDouble() == 123 && elevation->property("value").toDouble() == -45
              && roll->property("value").toDouble() == 67 && gimbal.mounting().azimuth() == installed.azimuth());
        Q_EMIT gimbal.mountingChanged(installed);
        std::unique_ptr<QObject> recreated(mountingComponent.createWithInitialProperties(positioning.properties));
        auto *recreatedContext = recreated ? QQmlEngine::contextForObject(recreated.get()) : nullptr;
        auto *recreatedAz = recreatedContext ? recreatedContext->objectForName(QStringLiteral("az")) : nullptr;
        check("recreated mounting page initializes from the complete installed value",
              recreatedAz && recreatedAz->property("value").toDouble() == installed.azimuth());
    };
    QQmlComponent serialModuleComponent(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Lidar/Sqaf/SqafModule.qml")));
    std::unique_ptr<QObject> serialModule(serialModuleComponent.create());
    auto *serialGimbal = serialModule ? serialModule->findChild<SqafDevice *>() : nullptr;
    check("serial settings owner is the real QML module", serialGimbal != nullptr);
    QQmlComponent networkModuleComponent(&engine);
    networkModuleComponent.setData(R"(
import QtQuick
import Lidar
import Lidar.Sqaf
import Lidar.Mczt
import Lidar.SimGimbal
import Lidar.Hfnl
import Lidar.LidarQ
import Lidar.SimCard
import Lidar.FixedTask
import Lidar.CycleTask
import Lidar.SnakeTask
import Lidar.UI
import Lidar.Charts
McztModule {
    property bool testOccupied: false
    readonly property bool isLocked: testOccupied
}
)", QUrl(QStringLiteral("inmemory:mczt-settings-probe.qml")));
    check("Mczt test component finishes loading", QTest::qWaitFor([&] {
        return networkModuleComponent.status() != QQmlComponent::Loading;
    }));
    if (networkModuleComponent.isError()) qWarning() << networkModuleComponent.errors();
    std::unique_ptr<QObject> networkModule(networkModuleComponent.create());
    auto *networkGimbal = networkModule ? networkModule->findChild<McztDevice *>() : nullptr;
    QQmlComponent simulatedModuleComponent(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbal/SimGimbalModule.qml")));
    std::unique_ptr<QObject> simulatedModule(simulatedModuleComponent.create());
    auto *simulatedGimbal = simulatedModule ? simulatedModule->findChild<SimGimbalDevice *>() : nullptr;
    check("all gimbal positioning pages have a real QML owner", networkGimbal && simulatedGimbal);
    if (serialGimbal) mountingPage(*serialGimbal);
    if (networkGimbal) mountingPage(*networkGimbal);
    if (simulatedGimbal) mountingPage(*simulatedGimbal);
    checkSimGimbalSpeeds(engine, check);
}
