#pragma once
#include "device_views.h"
#include "../surface_test_access.h"
#include "Workbench.h"
#include <QMetaProperty>
#include <QColor>
#include <QJSValue>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlListReference>
#include "SqafDevice.h"
#include "McztDevice.h"
#include "SimGimbalDevice.h"
#include "HfnlDevice.h"
#include "LidarQDevice.h"
#include "SimCardDevice.h"
#include "FixedTask.h"
#include "CycleTask.h"
#include "SnakeTask.h"
#include "BeamCompassItem.h"
#include <QQuickWindow>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

inline QObject *familyBackend(QObject *module)
{
    // 云台族基不是 QObject：在直接子对象中交叉转换找出云台设备。
    for (auto *child : module->findChildren<QObject *>(QString(), Qt::FindDirectChildrenOnly))
        if (dynamic_cast<GMBDeviceBase *>(child)) return child;
    return module->findChild<DAQDeviceBase *>(QString(), Qt::FindDirectChildrenOnly);
}

inline QList<QObject *> taskModules(QObject *module, const char *property)
{
    const QQmlListReference list(module, property);
    QList<QObject *> result;
    for (qsizetype i = 0; i < list.count(); ++i) result << list.at(i);
    return result;
}

inline bool selectTaskCards(QObject *module, const QList<QObject *> &cards)
{
    QQmlListReference list(module, "pickedCards");
    if (!list.clear()) return false;
    for (auto *card : cards) if (!list.append(card)) return false;
    return true;
}

// 重排真实任务页的已有分区，验证布局不控制对象创建，预览和运行始终共用唯一计划。
template<class Check>
void checkTaskSectionOrder(QObject *settings, QQmlEngine &engine, QQuickWindow &window, Check check)
{
    QQmlComponent component(&engine, QUrl("qrc:/qt/qml/Lidar/FixedTask/FixedTaskModule.qml"));
    QList<QObject *> gimbals;
    QList<DAQDeviceBase *> cards;
    for (auto *device : taskModules(settings, "gimbals")) gimbals << device;
    for (auto *device : taskModules(settings, "cards")) cards << qobject_cast<DAQDeviceBase *>(device);
    std::unique_ptr<QObject> page(component.createWithInitialProperties(
        {{"gimbals", QVariant::fromValue(gimbals)}, {"cards", QVariant::fromValue(cards)}}));
    auto *root = qobject_cast<QQuickItem *>(page.get());
    check("real task family page instantiates with its concrete plan", root != nullptr);
    if (!root) { qWarning() << component.errors(); return; }
    root->setSize(window.contentItem()->size());
    root->setParentItem(window.contentItem());
    QTest::qWait(30);
    auto *task = root->findChild<TaskBase *>(QString(), Qt::FindDirectChildrenOnly);
    const auto original = taskModules(root, "sections");
    check("task family owns four actual business sections", original.size() == 4);
    if (original.size() != 4) return;
    QPointer<QObject> plan = root->property("planPage").value<QObject *>(), run = original[3];
    QPointer<QObject> preview = taskModules(root, "mainPages").front()->property("contentItem").value<QObject *>();
    check("task preview and run borrow the sole plan object", plan && run && preview
          && original[1] == plan.data() && run->property("plan").value<QObject *>() == plan.data()
          && preview->property("plan").value<QObject *>() == plan.data());
    if (!plan || !run || !preview) return;
    int destroyed = 0;
    QObject watcher;
    QObject::connect(plan, &QObject::destroyed, &watcher, [&] { ++destroyed; });
    QQmlListReference sections(root, "sections");
    sections.clear();
    for (int index : {3, 0, 2, 1}) sections.append(original[index]);
    QTest::qWait(30);
    check("reordering sections retains every instance and the owned backend", plan && run && preview
          && root->findChild<TaskBase *>(QString(), Qt::FindDirectChildrenOnly) == task && destroyed == 0);
    if (!plan || !run || !preview) return;
    const auto ordered = taskModules(root, "sections");
    auto *first = qobject_cast<QQuickItem *>(ordered.front());
    auto *last = qobject_cast<QQuickItem *>(ordered.back());
    check("layout places run before the plan without dependency roles", ordered.front() == run.data()
          && ordered.back() == plan.data() && first->mapToItem(root, QPointF()).y() < last->mapToItem(root, QPointF()).y());
    QMetaObject::invokeMethod(plan.data(), "setAzimuth", Q_ARG(int, 0), Q_ARG(double, 23.0));
    check("edited plan updates preview and run without reconstruction",
          preview->property("preview").value<QJSValue>().toVariant().toMap()["rows"].toList().value(0)
              .toMap()["worldAz"] == QStringLiteral("23.00°")
          && run->property("plan").value<QObject *>() == plan.data() && destroyed == 0);
    page.reset();
    QCoreApplication::processEvents();
    check("destroying the task page releases all its objects exactly once", !plan && !preview && !run && destroyed == 1);
}

// 在小型 QML 所有权树中实际删除模块，覆盖不同于固定声明顺序的退场。
// 正、负类型边界均由真实 QML 引擎验证，预期拒收不污染运行警告日志。
template<class Check>
void checkDeviceModuleTypes(QQmlEngine &engine, Check check)
{
    const bool outputWarnings = engine.outputWarningsToStandardError();
    engine.setOutputWarningsToStandardError(false);
    {
        QQmlComponent component(&engine);
        component.setData(R"(import QtQml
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
import Lidar.TaskUI
QtObject { required property SqafDevice backend }
)", QUrl());
        SqafDevice correct(nullptr);
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        std::unique_ptr<QObject> accepted(component.createWithInitialProperties({{"backend", QVariant::fromValue(&correct)}}));
        check("QML exact backend property accepts its concrete device", accepted
              && accepted->property("backend").value<QObject *>() == &correct && warnings.isEmpty());
    }
    {
        QQmlComponent component(&engine);
        component.setData(R"(import QtQml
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
import Lidar.TaskUI
QtObject {
    id: root
    readonly property SqafDevice backend: root.SimGimbalDevice
})", QUrl());
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        std::unique_ptr<QObject> rejected(component.create());
        check("wrong attached-object result is rejected by the production-style typed binding",
              !rejected || rejected->property("backend").value<QObject *>() == nullptr);
        check("wrong concrete backend binding produces an explicit QML error",
              !warnings.isEmpty() || component.isError());
    }
    for (const auto *type : {"SqafDevice", "McztDevice", "SimGimbalDevice", "HfnlDevice",
                             "LidarQ450x200Device", "LidarQ640x128Device", "SimCardDevice",
                             "TaskBase", "FixedTask", "CycleTask", "SnakeTask"})
    {
        QQmlComponent component(&engine);
        component.setData(QByteArray("import Lidar\nimport Lidar.Sqaf\nimport Lidar.Mczt\nimport Lidar.SimGimbal\nimport Lidar.Hfnl\nimport Lidar.LidarQ\nimport Lidar.SimCard\nimport Lidar.FixedTask\nimport Lidar.CycleTask\nimport Lidar.SnakeTask\nimport Lidar.TaskUI\n") + type + " {}", QUrl());
        check("backend cannot be directly instantiated with ordinary QML construction", component.isError());
    }
    {
        QQmlComponent component(&engine);
        component.setData(R"(import QtQuick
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
import Lidar.TaskUI
Item { HfnlModule { id: card }; FixedTaskModule { id: task; gimbals: [card.family]; cards: [] } }
)", QUrl());
        std::unique_ptr<QObject> rejected(component.isError() ? nullptr : component.create());
        // 云台名单在 QML 中是 QtObject 列表，验族由任务登记时的 C++ 交叉转换完成。
        auto *fixed = rejected ? rejected->findChild<FixedTask *>() : nullptr;
        auto *daq = rejected ? rejected->findChild<DAQDeviceBase *>() : nullptr;
        check("task registration rejects a DAQ module as gimbal", !rejected || (daq && (!fixed || !fixed->addGimbal(daq))));
    }
    {
        QQmlComponent component(&engine);
        component.setData(R"(import QtQml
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
import Lidar.TaskUI
QtObject {
    id: root
    readonly property FixedTask backend: root.CycleTask
})", QUrl());
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        std::unique_ptr<QObject> rejected(component.create());
        check("wrong attached task is rejected by the concrete QML property",
              (!rejected || !rejected->property("backend").value<QObject *>())
              && (!warnings.isEmpty() || component.isError()));
    }
    {
        QQmlComponent component(&engine);
        component.setData(R"(import QtQuick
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
import Lidar.TaskUI
TaskModule {
    gimbals: []; cards: []
    settingsParameters: ({accumDefault: 10, settleDefault: 2, saveDirDefault: "file:///C:/"})
})", QUrl());
        std::unique_ptr<QObject> missing(component.isError() ? nullptr : component.create());
        check("task family rejects a missing required plan page", !missing && component.isError());
    }
    {
        QQmlComponent component(&engine);
        component.setData("import Lidar.UI\nModulePage {}", QUrl());
        std::unique_ptr<QObject> empty(component.create());
        check("device family allows concrete content to be supplied later", empty
              && taskModules(empty.get(), "mainPages").isEmpty() && taskModules(empty.get(), "sections").isEmpty());
    }

    engine.setOutputWarningsToStandardError(outputWarnings);
}

template<class Check>
void checkAngleHistoryModules(QQmlEngine &engine, Check check)
{
    QQmlComponent component(&engine);
    component.setData(R"(import QtQuick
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
import Lidar.TaskUI
Item {
    SimGimbalModule { id: first; objectName: "firstMount" }
    SimGimbalModule { id: second; objectName: "secondMount" }
    SimCardModule { objectName: "samplingCard"; gimbals: [first ? first.family : null, second ? second.family : null].filter(item => item !== null) }
})", QUrl());
    std::unique_ptr<QObject> root(component.create());
    check("sampling uses actual QML device families", root != nullptr);
    if (!root) return;
    auto *first = root->findChild<QObject *>("firstMount");
    auto *second = root->findChild<QObject *>("secondMount");
    auto *cardModule = root->findChild<QObject *>("samplingCard");
    auto *gimbal = second->findChild<SimGimbalDevice *>();
    auto *card = cardModule->findChild<SimCardDevice *>();
    auto *chart = second->findChild<AngleChartItem *>();
    check("gimbal module owns its only angle chart", chart && second->findChildren<AngleChartItem *>().size() == 1);
    if (!gimbal || !card || !chart) return;
    const RxTime begin{std::chrono::duration_cast<RxTime::duration>(std::chrono::nanoseconds{1700000000123456700LL})};
    const RxTime end = begin + std::chrono::milliseconds(60);
    chart->append(begin, 0, 0, 359, 10);
    chart->append(begin + std::chrono::milliseconds(20), 0, 0, 359, 10);
    chart->append(begin + std::chrono::milliseconds(40), 0, 0, 1, 20);
    chart->append(begin + std::chrono::milliseconds(80), 0, 0, 90, 30);
    const auto query = [&](QObject *source, RxTime from, RxTime to) {
        QVariant result;
        const bool invoked = QMetaObject::invokeMethod(cardModule, "worldHistory", Qt::DirectConnection,
            Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, QVariant::fromValue(source)),
            Q_ARG(QVariant, QVariant::fromValue(from)), Q_ARG(QVariant, QVariant::fromValue(to)));
        check("history query executes synchronously through both QML modules", invoked);
        return result;
    };
    const auto result = query(second, begin, end);
    const auto history = result.value<WorldPoseHistory>();
    check("QML forwards typed history without JS array or time conversion",
          result.metaType() == QMetaType::fromType<WorldPoseHistory>() && history.size() == 2
          && history.front().first == begin && history.back().first == begin + std::chrono::milliseconds(40)
          && history.front().second.azimuth() == 359 && history.back().second.azimuth() == 1);
    check("QML query preserves missing-window rejection", query(second, begin - std::chrono::seconds(1), end)
          .value<WorldPoseHistory>().empty());
    check("virtual QML card rejects a module outside its mounts", !query(root.get(), begin, end).isValid());
    check("no gimbal backend exposes angle chart registration",
          gimbal->metaObject()->indexOfProperty("angleHistory") < 0);
    card->setMount(1);
    gimbal->open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
    card->open();
    check("module angle chart receives live history", QTest::qWaitFor([&] {
        const auto now = std::chrono::system_clock::now();
        return gimbal->device().isOpen() && card->device().isOpen() && !chart->worldHistory(now, now).empty();
    }));
    delete first;
    check("removing an earlier mount does not redirect history to a stale index",
          card->mountOptions().size() == 1 && !query(second, begin, end).value<WorldPoseHistory>().empty());
    int completed = 0;
    QSignalSpy consumed(card, &SimCardDevice::specReady);
    check("fixed-window acquisition begins before chart destruction",
          card->begin(card->collectorFor(1, {}), [&](auto) { ++completed; }, {}));
    delete chart;
    check("QML query rejects destroyed chart without backend pointer", query(second, begin, end).value<WorldPoseHistory>().empty());
    QTest::qWait(1400);
    check("deadline with missing chart silently produces no completed or consumed frame", completed == 0 && consumed.isEmpty());
    card->stop({});
}

template<class Check>
void checkModuleOwnership(QQmlEngine &engine, Check check)
{
    checkDeviceModuleTypes(engine, check);
    checkAngleHistoryModules(engine, check);
    for (const bool removeGimbal : {true, false})
    {
        QQmlComponent component(&engine);
        component.setData(R"(import QtQuick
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
import Lidar.TaskUI
Item {
    id: root
    SimGimbalModule { id: gimbal }
    SimCardModule { id: card; gimbals: gimbal ? [gimbal.family] : [] }
    FixedTaskModule { gimbals: gimbal ? [gimbal.family] : []; cards: card ? [card.family] : [] }
})", QUrl());
        std::unique_ptr<QObject> root(component.create());
        check("QML owners instantiate without a C++ device hub", root != nullptr);
        if (!root) { qWarning() << component.errors(); continue; }
        auto *gimbalModule = root->findChild<QObject *>("SimGimbalModule");
        auto *cardModule = root->findChild<QObject *>("SimCardModule");
        auto *taskModule = root->findChild<QObject *>("FixedTaskModule");
        QPointer<SimGimbalDevice> gimbal = gimbalModule->findChild<SimGimbalDevice *>();
        QPointer<SimCardDevice> card = cardModule->findChild<SimCardDevice *>();
        QPointer<TaskBase> task = taskModule->findChild<TaskBase *>();
        check("each QML owner is the QObject parent of its own final backend",
              gimbal && card && task && gimbal->parent() == gimbalModule
              && card->parent() == cardModule && task->parent() == taskModule);
        if (!gimbal || !card || !task) continue;
        check("repeated attached lookup returns the sole existing backend",
              qmlAttachedPropertiesObject<SimGimbalDevice>(gimbalModule) == gimbal.data()
              && qmlAttachedPropertiesObject<SimCardDevice>(cardModule) == card.data()
              && qmlAttachedPropertiesObject<FixedTask>(taskModule) == task.data()
              && familyBackend(gimbalModule) == gimbal.data()
              && cardModule->findChildren<DAQDeviceBase *>(QString(), Qt::FindDirectChildrenOnly).size() == 1);
        gimbal->open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
        card->open();
        const bool ready = QTest::qWaitFor([&] {
            const auto now = std::chrono::system_clock::now();
            auto *history = gimbalModule->findChild<AngleChartItem *>();
            return gimbal->device().isOpen() && card->device().isOpen() && history && !history->worldHistory(now, now).empty();
        });
        check("typed QML task selection accepts its registered card", selectTaskCards(taskModule, {card.data()}));
        bool started = false;
        const bool invoked = ready && QMetaObject::invokeMethod(taskModule, "start", Q_RETURN_ARG(bool, started),
            Q_ARG(QVariant, QVariant::fromValue(QList<double>{17.0})), Q_ARG(QVariant, QVariant(60.0)));
        check("task starts through its QML owner and locks the borrowed devices", invoked && started
              && task->running() && gimbal->device().holder().has_value() && card->device().holder().has_value());
        if (removeGimbal)
        {
            delete gimbalModule;
            check("deleting QML gimbal owner destroys backend and cancels borrowing task", !gimbal && !task->running()
                  && taskModules(taskModule, "gimbals").isEmpty());
            check("surviving virtual-card module releases its deleted mount", !card->device().isOpen() && card->mountOptions().isEmpty());
        }
        else
        {
            delete cardModule;
            check("deleting QML card owner destroys backend and releases task locks", !card && !task->running()
                  && !gimbal->device().holder().has_value() && taskModules(taskModule, "cards").isEmpty());
        }
        root.reset();
        check("destroying QML ownership tree leaves no task or device backend", !task && !gimbal && !card);
        QCoreApplication::processEvents();
    }
}

// 检查真实页面装配、切页和顶部几何，不为生产组件添加测试接口。
template<class Check>
void checkWorkbench(Workbench &workbench, QQuickWindow &window, const QDir &output, Check check)
{
    // 测试读取内部 QObject 子树仅用于断言真实所有权；生产顶层无此探查路径。
    QList<QObject *> modules;
    QVariantList pages;
    const QQmlListReference entries(&window, "pages");
    for (qsizetype i = 0; i < entries.count(); ++i)
    {
        auto *module = entries.at(i);
        modules.append(module);
        QVariantMap row;
        for (const char *name : {"name", "subtitle", "kind", "mainMinWidth", "mainMargin"})
        {
            auto value = module->property(name);
            if (value.metaType() == QMetaType::fromType<QJSValue>()) value = value.value<QJSValue>().toVariant();
            row.insert(QString::fromLatin1(name), value);
        }
        row.insert("statusSource", QVariant::fromValue(module));
        row.insert("logSource", QVariant::fromValue(module));
        pages.append(row);
        check("QML module exposes no backend, device, task or raw log-source property",
              module->metaObject()->indexOfProperty("backend") == -1
              && module->metaObject()->indexOfProperty("device") == -1
              && module->metaObject()->indexOfProperty("task") == -1
              && module->metaObject()->indexOfProperty("logSource") == -1);
        check("page exposes native items instead of template descriptors", module->metaObject()->indexOfProperty("viewTemplate") == -1
              && module->metaObject()->indexOfProperty("sectionTemplates") == -1);
    }
    check("workbench has seven devices and three tasks", pages.size() == 10);
    check("workbench exposes no status table refresh or current-page interface",
          workbench.metaObject()->indexOfProperty("statuses") == -1
          && workbench.metaObject()->indexOfProperty("currentPage") == -1
          && workbench.metaObject()->indexOfSignal("statusesChanged()") == -1
          && workbench.metaObject()->indexOfSignal("currentPageChanged()") == -1
          && workbench.metaObject()->indexOfMethod("refresh()") == -1
          && window.property("currentPage").toInt() == 0);
    if (pages.size() != 10) return;
    // 顶层只摆放页面实例；型号在自己的 QML 末端连接后端与图窗。
    const auto angleItems = visualItems<AngleChartItem>(window.contentItem());
    const auto templateItems = visualItems<QQuickItem>(window.contentItem());
    std::array<QPointer<QQuickItem>, 10> pageRoots{}, mainViews{};
    for (int i = 0; i < 10; ++i)
    {
        const auto row = pages[i].toMap();
        auto *source = row["logSource"].value<QObject *>();
        check("page entries contain flat label and view parameters without a page address or props envelope",
              row.size() == 7 && !row.contains("page") && !row.contains("props")
              && !row.contains("device") && !row.contains("charts")
              && row["mainMinWidth"].toInt() == (i < 7 ? 480 : 560)
              && row["mainMargin"].toInt() == (i < 7 ? 0 : 12));
        for (auto *candidate : templateItems)
            if (candidate->property("minimumPageWidth").isValid()
                && candidate == source)
                pageRoots[i] = candidate;
        if (auto *root = pageRoots[i].data())
        {
            check("module itself is the resident page in a stack host without an outer Loader",
                  root == modules[i] && root->parentItem() && root->parentItem()->parentItem()
                  && root->parentItem()->parentItem()->inherits("QQuickStackLayout"));
            int viewCount = 0, logCount = 0;
            for (auto *candidate : visualItems<QQuickItem>(root))
            {
                if (QByteArray(candidate->metaObject()->className()).startsWith("TabPane"))
                    { mainViews[i] = candidate; ++viewCount; }
                if (candidate->property("title") == QStringLiteral("日志")
                    && candidate->property("logSource").value<QObject *>() == source) ++logCount;
            }
            check("resident common page loads exactly one main view and its own log section", viewCount == 1 && logCount == 1);
        }
        else check("resident common page is instantiated", false);
    }
    QList<QObject *> networks;
    const std::array<double, 3> intervals{
        std::chrono::duration<double>(SqafConfig::uplinkInterval).count(),
        std::chrono::duration<double>(McztConfig::uplinkInterval).count(),
        std::chrono::duration<double>(SimGimbalConfig::uplinkInterval).count()};
    const std::array<double, 3> windows{
        std::chrono::duration<double>(SqafConfig::angleChartWindow).count(),
        std::chrono::duration<double>(McztConfig::angleChartWindow).count(),
        std::chrono::duration<double>(SimGimbalConfig::angleChartWindow).count()};
    for (int i = 0; i < 7; ++i)
    {
        const auto row = pages[i].toMap();
        auto *device = familyBackend(modules[i]);
        if (!device) { check("device template has a live owner", false); continue; }
        auto *core = device->property("device").value<DeviceBase *>();
        const auto chart = ProbeViews::charts(*device);
        check("concrete backend has its QObject family and owns its mechanism", core && core->parent() == device
              && device->metaObject()->superClass() == (i < 3 ? &GMBDeviceBase::staticMetaObject : &DAQDeviceBase::staticMetaObject));
        check("exactly one C++ device belongs to each QML module",
              device->findChildren<DeviceBase *>(QString(), Qt::FindDirectChildrenOnly).size() == 1
              && modules[i]->findChildren<DeviceBase *>(QString(), Qt::FindDirectChildrenOnly).isEmpty());
        bool hasPage = false, hasFamily = false;
        for (auto *meta = modules[i]->metaObject(); meta; meta = meta->superClass()) {
            hasPage = hasPage || QByteArray(meta->className()).startsWith("ModulePage");
            hasFamily = hasFamily || QByteArray(meta->className()).startsWith("GMBModule")
                || QByteArray(meta->className()).startsWith("DAQModule");
        }
        check("concrete QML page uses common page without mandatory family inheritance", hasPage && !hasFamily);
        check("page exports its backend only through its typed family reference",
              modules[i]->property("family").value<QObject *>() == device);
        if (i >= 3)
        {
            check("DAQ backend no longer exposes editable acquisition settings or virtual range properties",
                  device->metaObject()->indexOfProperty("save") == -1
                  && device->metaObject()->indexOfProperty("saveDir") == -1
                  && device->metaObject()->indexOfProperty("saveDirText") == -1
                  && device->metaObject()->indexOfProperty("accum") == -1
                  && device->metaObject()->indexOfProperty("accumMin") == -1
                  && device->metaObject()->indexOfProperty("accumMax") == -1);
            QQuickItem *control = nullptr;
            for (auto *item : visualItems<QQuickItem>(qobject_cast<QQuickItem *>(modules[i])))
                if (item->property("device").value<QObject *>() == device
                    && item->property("acquisition").value<QObject *>() == modules[i])
                    control = item;
            const auto limits = device->property("acquisitionParameters").toMap();
            check("DAQ module owns initial acquisition settings", control
                  && modules[i]->property("accum") == limits["accumDefault"]
                  && modules[i]->property("saveDir") == limits["saveDirDefault"]
                  && !control->property("accum").isValid() && !control->property("saveDir").isValid());
            QQuickItem *toggle = nullptr;
            QQuickItem *accumulation = nullptr, *directory = nullptr, *cancelButton = nullptr;
            if (control)
                for (auto *item : visualItems<QQuickItem>(control))
                {
                    if (item->metaObject()->indexOfSignal("committed(bool)") >= 0) toggle = item;
                    if (item->metaObject()->indexOfSignal("committed(QVariant)") >= 0
                        && item->property("minimum") == limits["accumMin"]
                        && item->property("maximum") == limits["accumMax"]) accumulation = item;
                    if (item->metaObject()->indexOfSignal("committed(QUrl)") >= 0) directory = item;
                    if (item->metaObject()->indexOfSignal("clicked()") >= 0
                        && item->property("text") == QStringLiteral("停止采集")) cancelButton = item;
                }
            check("DAQ checkbox keeps save state in QML only", toggle
                  && QMetaObject::invokeMethod(toggle, "committed", Q_ARG(bool, true))
                  && modules[i]->property("save").toBool() && !device->property("save").isValid());
            if (toggle) QMetaObject::invokeMethod(toggle, "committed", Q_ARG(bool, false));
            QSignalSpy settingsLogs(modules[i], SIGNAL(logMessage(QString)));
            const int changedAccum = limits["accumDefault"].toInt() + 1;
            check("DAQ accumulation editor updates module and logs once in QML", accumulation
                  && QMetaObject::invokeMethod(accumulation, "committed", Q_ARG(QVariant, QVariant(changedAccum)))
                  && modules[i]->property("accum").toInt() == changedAccum
                  && settingsLogs.count() == 1
                  && settingsLogs.front().front().toString().contains(QStringLiteral("累积时间")));
            if (accumulation) QMetaObject::invokeMethod(accumulation, "committed", Q_ARG(QVariant, QVariant(changedAccum)));
            check("unchanged QML accumulation does not duplicate logs", settingsLogs.count() == 1);
            const auto folder = QUrl::fromLocalFile(QDir::tempPath() + QStringLiteral("/中文 空格#100%"));
            check("DAQ folder editor preserves URL without backend readback", directory
                  && QMetaObject::invokeMethod(directory, "committed", Q_ARG(QUrl, folder))
                  && modules[i]->property("saveDir").toUrl() == folder
                  && directory->property("value").toUrl() == folder);
            check("DAQ start slot receives the complete acquisition snapshot",
                  device->metaObject()->indexOfMethod("startTest(int,bool,QUrl)") >= 0
                  && device->metaObject()->indexOfMethod("onTestStart(int,bool,QUrl)") == -1
                  && device->metaObject()->indexOfMethod("onTestStart(bool)") == -1);
            check("DAQ exposes one cancellation name without old stop entry",
                  device->metaObject()->indexOfMethod("cancelTest()") >= 0
                  && device->metaObject()->indexOfMethod("onTestStop()") == -1
                  && device->metaObject()->indexOfMethod("stopTest()") == -1);
            settingsLogs.clear();
            check("idle stop button can repeat and logs only from QML", cancelButton
                  && QMetaObject::invokeMethod(cancelButton, "clicked")
                  && QMetaObject::invokeMethod(cancelButton, "clicked")
                  && !core->holder().has_value() && settingsLogs.count() == 2
                  && settingsLogs[0][0].toString() == QStringLiteral("测试已停止")
                  && settingsLogs[1][0].toString() == QStringLiteral("测试已停止"));
            if (i == 4 || i == 5)
                check("LidarQ manual parameter send takes the clicked accumulation",
                      device->metaObject()->indexOfMethod("sendParams(int)") >= 0
                      && device->metaObject()->indexOfMethod("onSendParams(int)") == -1
                      && device->metaObject()->indexOfMethod("onSendParams()") == -1);
            modules[i]->setProperty("accum", limits["accumDefault"]);
            modules[i]->setProperty("saveDir", limits["saveDirDefault"]);
        }
        QSignalSpy moduleLogs(modules[i], SIGNAL(logMessage(QString)));
        const QString message = QStringLiteral("module-log-%1").arg(i);
        bool sent = false;
        std::jthread logWorker([&] {
            sent = QMetaObject::invokeMethod(device->property("device").value<QObject *>(), "logMessage", Qt::DirectConnection,
                                             Q_ARG(QString, message));
        });
        logWorker.join();
        check("worker log reaches only its QML module once on the event loop", sent && moduleLogs.isEmpty()
              && QTest::qWaitFor([&] { return moduleLogs.count() == 1; })
              && moduleLogs.front().front().toString() == message);
        int displayed = 0;
        if (pageRoots[i])
            for (auto *child : pageRoots[i]->findChildren<QObject *>())
                if (child->inherits("QQuickTextArea")) displayed += child->property("text").toString().count(message);
        check("module log is displayed once by its inherited common page", displayed == 1);

        check("QML module owns exactly one device and retains the concrete chart specification",
              device->parent() == modules[i] && !taskModules(modules[i], "mainPages").isEmpty()
              && chart.properties["device"].value<QObject *>() == device);
        check("device page subscribes to the QML public log signal", row["logSource"].value<QObject *>() == modules[i]);
        bool readOnlyStatus = row["statusSource"].value<QObject *>() == modules[i];
        for (const char *name : {"isOpen", "holder"})
        {
            const auto property = core->metaObject()->property(core->metaObject()->indexOfProperty(name));
            readOnlyStatus = readOnlyStatus && property.isValid() && property.isReadable() && !property.isWritable()
                && !property.hasNotifySignal();
        }
        check("device exposes read-only facts with resource notifications and no cached display text", readOnlyStatus
              && device->metaObject()->indexOfProperty("status") == -1
              && modules[i]->metaObject()->indexOfProperty("status") == -1
              && modules[i]->property("deviceState").value<QObject *>() == core
              && device->metaObject()->indexOfSignal("statusChanged()") == -1);
        bool noReadback = true;
        for (const char *name : {"angleConfiguration", "plotConfiguration", "homPlotConfiguration",
                                 "cdlPlotConfiguration", "truthConfiguration"})
            noReadback = noReadback && device->metaObject()->indexOfProperty(name) == -1;
        check("device no longer exposes chart-configuration readback properties", noReadback);
        const auto sections = ProbeViews::sections(*device);
        const auto submittedSections = taskModules(modules[i], "sections");
        bool sectionsMatch = sections.size() == submittedSections.size();
        for (int j = 0; sectionsMatch && j < sections.size(); ++j)
            sectionsMatch = QByteArray(submittedSections[j]->metaObject()->className()).startsWith(
                sections[j].source.fileName().chopped(4).toUtf8());
        check("device family arranges concrete section instances in the original order", sectionsMatch);
        if (i == 1 || (i >= 3 && i <= 5))
        {
            auto *settings = modules[i];
            const auto parameters = device->property("connectionParameters").toMap();
            const auto connection = std::find_if(templateItems.cbegin(), templateItems.cend(), [&](auto *candidate) {
                return candidate->property("settings").template value<QObject *>() == settings
                    && candidate->property("parameters").toMap().contains("networkInterfaceOptions");
            });
            check("network settings live in each QML module without backend readback",
                  !networks.contains(settings) && device->metaObject()->indexOfProperty("network") == -1
                  && device->metaObject()->indexOfProperty("hostPort") == -1
                  && connection != templateItems.cend()
                  && (*connection)->property("title") == QStringLiteral("设备连接")
                  && (*connection)->property("expanded").toBool());
            check("network defaults retain model addresses and optional MAC", parameters["hasDeviceMAC"].toBool() == (i != 1)
                  && settings->property("hostIPv4") == parameters["hostIPv4Default"]
                  && settings->property("deviceIPv4") == parameters["deviceIPv4Default"]
                  && settings->property("hostPort") == parameters["hostPortDefault"]
                  && settings->property("devicePort") == parameters["devicePortDefault"]
                  && settings->property("networkInterfaceIndex") == parameters["networkInterfaceDefault"]);
            if (connection != templateItems.cend())
            {
                networks.append(settings);
                QQuickItem *portEditor = nullptr, *connectButton = nullptr;
                for (auto *fieldRow : visualItems<QQuickItem>(*connection)) {
                    if (fieldRow->property("label") == QStringLiteral("本机端口"))
                        for (auto *field : visualItems<QQuickItem>(fieldRow))
                            if (field->property("minimum").isValid() && field->property("value").isValid())
                                portEditor = field;
                    if (fieldRow->property("text") == QStringLiteral("连接")
                        && fieldRow->metaObject()->indexOfSignal("clicked()") >= 0) connectButton = fieldRow;
                }
                const int oldPort = settings->property("hostPort").toInt();
                const int editedPort = oldPort == 65535 ? oldPort - 1 : oldPort + 1;
                QSignalSpy logs(settings, SIGNAL(logMessage(QString)));
                check("actual network editor updates only its QML module and logs once", portEditor
                      && QMetaObject::invokeMethod(portEditor, "committed", Q_ARG(QVariant, QVariant(editedPort)))
                      && settings->property("hostPort").toInt() == editedPort && logs.count() == 1);
                if (portEditor) QMetaObject::invokeMethod(portEditor, "committed", Q_ARG(QVariant, QVariant(editedPort)));
                check("same network draft value does not duplicate logs", logs.count() == 1);
                // 实际连接按钮走非法下标，验证拒绝反馈且不接触真实网卡。
                const int oldIndex = settings->property("networkInterfaceIndex").toInt();
                settings->setProperty("networkInterfaceIndex", -1);
                logs.clear();
                check("network button reports failed submission without a success log", connectButton
                      && QMetaObject::invokeMethod(connectButton, "clicked") && !core->isOpen()
                      && logs.count() == 1 && logs.front().front().toString().contains(QStringLiteral("未选择有效网卡")));
                settings->setProperty("networkInterfaceIndex", oldIndex);
                // 独立重建同一分区，确认表单不被组件初值覆盖。
                QQmlComponent rebuiltComponent(qmlEngine(settings), sections.front().source);
                check("network section component is ready", QTest::qWaitFor([&] { return !rebuiltComponent.isLoading(); }));
                std::unique_ptr<QObject> rebuilt(rebuiltComponent.createWithInitialProperties(sections.front().properties));
                check("recreated network section keeps module draft", rebuilt
                      && rebuilt->property("settings").value<QObject *>() == settings
                      && settings->property("hostPort").toInt() == editedPort);
                settings->setProperty("hostPort", oldPort);
                check("network editor follows its QML owner", portEditor && portEditor->property("value").toInt() == oldPort);
            }
        }
        if (i < 3)
        {
            const QVariantMap expected{{"windowSeconds", windows[i]}, {"intervalSeconds", intervals[i]}, {"historySeconds", 3600.0}};
            const auto item = std::find_if(angleItems.cbegin(), angleItems.cend(), [&](auto *candidate) {
                return candidate->property("device").template value<QObject *>() == device;
            });
            check("concrete gimbal template configures its actual angle chart before completion",
                  chart.properties["configuration"].toMap() == expected
                  && item != angleItems.cend() && (*item)->configuration() == expected);
        }
    }
    check("four network pages keep independent QML settings", networks.size() == 4);
    std::array<TaskBase *, 3> tasks{};
    const QStringList names{QStringLiteral("单轴采集"), QStringLiteral("环形四轴"), QStringLiteral("蛇形四轴")};
    for (int i = 0; i < 3; ++i)
    {
        const auto row = pages[7 + i].toMap();
        tasks[i] = modules[7 + i]->findChild<TaskBase *>(QString(), Qt::FindDirectChildrenOnly);
        check("task page title and fixed kind match", row["kind"] == "task" && row["name"] == names[i]
              && tasks[i] && taskModules(modules[7 + i], "mainPages").size() == 1
              && tasks[i]->property("beamCount").toInt() == (i == 0 ? 1 : 4));
        if (!tasks[i]) return;
        check("task backend is owned uniquely by its QML entry", tasks[i]->parent() == modules[7 + i]
              && modules[7 + i]->findChildren<TaskBase *>().size() == 1);
        for (const char *name : {"displayName", "subtitle", "settingsParameters"}) {
            const auto metadata = tasks[i]->metaObject()->property(tasks[i]->metaObject()->indexOfProperty(name));
            check("task identity and configuration are read-only C++ facts", metadata.isConstant() && !metadata.isWritable());
        }
        check("task QML consumes C++ identity and settings without a description relay",
              row["name"] == tasks[i]->property("displayName") && row["subtitle"] == tasks[i]->property("subtitle")
              && modules[7 + i]->property("settingsParameters").toMap() == TaskBase::settingsParameters());
        for (const char *property : {"gimbal", "gimbals", "cards", "save", "saveDir", "saveDirText", "settle", "settleMin", "settleMax", "accum"})
            check("task backend has no editable form or selection readback property",
                  tasks[i]->metaObject()->indexOfProperty(property) < 0);
        check("task QML module owns the documented initial settings",
              modules[7 + i]->property("accum").toInt() == 10 && modules[7 + i]->property("settle").toInt() == 2
              && !modules[7 + i]->property("save").toBool()
              && modules[7 + i]->property("saveDir").toUrl() == QUrl::fromLocalFile(QDir::currentPath()));
        check("task owns its accumulation range without querying card pages",
              taskModules(modules[7 + i], "pickedCards").isEmpty()
              && modules[7 + i]->property("accumMin").toInt() == TaskBase::settingsParameters()["accumMin"].toInt()
              && modules[7 + i]->property("accumMax").toInt() == TaskBase::settingsParameters()["accumMax"].toInt());
        const double taskSpeed = modules[7 + i]->property("panSpeed").toDouble();
        const QVariant deviceSpeed = modules[1]->property("panSpeed");
        modules[1]->setProperty("panSpeed", taskSpeed + 1);
        check("task movement settings do not follow device page edits",
              modules[7 + i]->property("panSpeed").toDouble() == taskSpeed);
        modules[1]->setProperty("panSpeed", deviceSpeed);
        const auto sections = taskModules(modules[7 + i], "sections");
        check("task family supplies four actual business sections", sections.size() == 4);
        const QStringList planTypes{"FixedTaskPlan", "CycleTaskPlan", "SnakeTaskPlan"};
        const QStringList sectionTypes{"TaskSelectionSection", planTypes[i], "TaskSaveSection", "TaskRunSection"};
        bool layoutMatches = sections.size() == sectionTypes.size();
        for (qsizetype j = 0; j < sections.size() && j < sectionTypes.size(); ++j)
            layoutMatches = layoutMatches && QByteArray(sections[j]->metaObject()->className()).startsWith(sectionTypes[j].toUtf8());
        check("task retains its own plan and family section order", layoutMatches);
        check("task plan contract is a single owned section instance", sections.size() == 4
              && modules[7 + i]->property("planPage").value<QObject *>() == sections[1]
              && sections[3]->property("plan").value<QObject *>() == sections[1]);
        bool hasTaskFamily = false;
        for (auto *meta = modules[7 + i]->metaObject(); meta; meta = meta->superClass())
            hasTaskFamily = hasTaskFamily || QByteArray(meta->className()).startsWith("TaskModule");
        check("concrete task page inherits its QML task family", hasTaskFamily);
        const auto property = tasks[i]->metaObject()->property(tasks[i]->metaObject()->indexOfProperty("beamCount"));
        check("task kind is constant and old selector API is absent", property.isConstant() && !property.isWritable()
              && tasks[i]->metaObject()->indexOfProperty("shape") == -1
              && tasks[i]->metaObject()->indexOfProperty("logSource") == -1);
    }
    check("task pages own separate runtimes and logs",
          qobject_cast<FixedTask *>(tasks[0]) && qobject_cast<CycleTask *>(tasks[1]) && qobject_cast<SnakeTask *>(tasks[2]));
    std::array<QQuickItem *, 3> plans{}, previews{}, selections{}, saves{}, runs{};
    for (auto *item : visualItems<QQuickItem>(window.contentItem()))
        for (int i = 0; i < 3; ++i)
            if (item->property("task").value<QObject *>() == tasks[i]
                || item->property("settings").value<QObject *>() == modules[7 + i])
            {
                if (item->property("azimuths").isValid()) plans[i] = item;
                if (item->property("preview").isValid()) previews[i] = item;
                if (item->property("title") == QStringLiteral("任务设置")) selections[i] = item;
                if (item->property("title") == QStringLiteral("落盘")) saves[i] = item;
                if (item->property("title") == QStringLiteral("运行控制")) runs[i] = item;
            }
    check("each task page owns QML input and preview objects", std::all_of(plans.begin(), plans.end(), [](auto *p) { return p; })
          && std::all_of(previews.begin(), previews.end(), [](auto *p) { return p; }));
    if (std::find(plans.begin(), plans.end(), nullptr) != plans.end()
        || std::find(previews.begin(), previews.end(), nullptr) != previews.end()) return;
    const bool sectionsLoaded = std::all_of(selections.begin(), selections.end(), [](auto *p) { return p; })
        && std::all_of(saves.begin(), saves.end(), [](auto *p) { return p; })
        && std::all_of(runs.begin(), runs.end(), [](auto *p) { return p; });
    check("all three task pages load all three family business sections", sectionsLoaded);
    if (!sectionsLoaded) return;
    auto *pageEngine = qmlEngine(plans[0]);
    check("task input belongs to its page engine", pageEngine != nullptr);
    if (pageEngine)
    {
        checkTaskSectionOrder(modules[7], *pageEngine, window, check);
        checkModuleOwnership(*pageEngine, check);
    }
    const std::array<int, 3> styles{BeamCompassItem::Point, BeamCompassItem::Cycle, BeamCompassItem::Snake};
    for (int i = 0; i < 3; ++i)
    {
        const auto compasses = visualItems<BeamCompassItem>(previews[i]);
        check("preview borrows its page plan and receives the concrete task path style",
              previews[i]->property("plan").value<QObject *>() == plans[i]
              && previews[i]->property("pathStyle").toInt() == styles[i]
              && compasses.size() == 1 && compasses.front()->pathStyle() == styles[i]
              && tasks[i]->metaObject()->indexOfProperty("plan") == -1);
        check("run section and preview borrow the same live plan without a C++ plan cache",
              runs[i]->property("plan").value<QObject *>() == plans[i]
              && tasks[i]->metaObject()->indexOfProperty("plan") == -1);
    }
    const auto anglesOf = [](QObject *plan) { return plan->property("azimuths").value<QList<double>>(); };
    const auto previewOf = [&](int i) { return previews[i]->property("preview").value<QJSValue>().toVariant().toMap(); };
    const auto toggleDevice = [&](const QString &name) {
        for (auto *item : visualItems<QQuickItem>(selections[0]))
            if (item->property("text").toString().startsWith(name)
                && item->metaObject()->indexOfSignal("toggled()") >= 0)
            {
                item->setProperty("checked", true);
                return QMetaObject::invokeMethod(item, item->property("selected").isValid() ? "clicked" : "toggled");
            }
        return false;
    };
    check("family selector writes the chosen gimbal and card through actual QML controls",
          toggleDevice(QStringLiteral("虚拟云台")) && toggleDevice(QStringLiteral("虚拟采集卡"))
          && modules[7]->property("gimbal").value<QObject *>() == familyBackend(modules[2])
          && taskModules(modules[7], "pickedCards").contains(familyBackend(modules[6])));
    QMetaObject::invokeMethod(plans[0], "setAzimuth", Q_ARG(int, 0), Q_ARG(double, 17.0));
    QQuickItem *saveToggle = nullptr, *savePath = nullptr;
    for (auto *item : visualItems<QQuickItem>(saves[0]))
    {
        if (item->metaObject()->indexOfSignal("committed(bool)") >= 0) saveToggle = item;
        if (item->metaObject()->indexOfSignal("committed(QUrl)") >= 0) savePath = item;
    }
    const auto saveUrl = QUrl::fromLocalFile(output.absolutePath());
    check("family save controls update task settings with the original URL type", saveToggle && savePath
          && QMetaObject::invokeMethod(saveToggle, "committed", Q_ARG(bool, true))
          && QMetaObject::invokeMethod(savePath, "committed", Q_ARG(QUrl, saveUrl))
          && modules[7]->property("save").toBool() && modules[7]->property("saveDir").toUrl() == saveUrl);
    for (const auto &[label, property] : std::array<std::pair<QString, const char *>, 2>{{
             {QStringLiteral("停稳等待（s）"), "settle"}, {QStringLiteral("累积时间（s，各卡）"), "accum"}}})
    {
        QQuickItem *editor = nullptr;
        for (auto *row : visualItems<QQuickItem>(runs[0]))
            if (row->property("label") == label)
                for (auto *field : visualItems<QQuickItem>(row))
                    if (field->property("minimum").isValid() && field->property("value").isValid()) editor = field;
        const auto before = modules[7]->property(property).toInt();
        check("family timing editor writes its owning task and keeps other pages independent", editor
              && QMetaObject::invokeMethod(editor, "committed", Q_ARG(QVariant, QVariant(before + 1)))
              && modules[7]->property(property).toInt() == before + 1
              && modules[8]->property(property).toInt() == before && modules[9]->property(property).toInt() == before);
        modules[7]->setProperty(property, before);
        check("family timing editor follows restored task values", editor && editor->property("value").toInt() == before);
    }
    check("task selections and settings stay independent",
          !taskModules(modules[8], "pickedCards").contains(familyBackend(modules[6]))
          && modules[8]->property("gimbal").value<QObject *>() == familyBackend(modules[0])
          && anglesOf(plans[1])[0] == 0.0 && !modules[8]->property("save").toBool()
          && !modules[9]->property("save").toBool());
    auto *gimbal = modules[2]->findChild<SimGimbalDevice *>(QString(), Qt::FindDirectChildrenOnly);
    check("QML preview receives the typed family reference", gimbal && modules[7]->property("gimbal").value<QObject *>() == familyBackend(modules[2]));
    if (gimbal)
    {
        QSignalSpy refreshes(previews[0], SIGNAL(previewChanged()));
        const auto oldMount = gimbal->mounting();
        check("QML preview starts with edited world azimuth", previewOf(0)["rows"].toList()[0].toMap()["worldAz"] == QStringLiteral("17.00°"));
        check("preview mounting edit accepted", gimbal->setMounting(WorldModel(12, 0), {}));
        check("mounting notification recomputes QML gimbal angles once", refreshes.count() == 1
              && previewOf(0)["rows"].toList()[0].toMap()["pan"] == QStringLiteral("5.00°"));
        const auto oldSpeed = modules[2]->property("panSpeed");
        modules[2]->setProperty("panSpeed", oldSpeed.toDouble() - 1);
        modules[2]->setProperty("panSpeed", oldSpeed);
        check("speed changes do not rebuild the QML plan preview", refreshes.count() == 1);
        Q_EMIT gimbal->mountingChanged(WorldModel(7, 0));
        check("plan preview uses the mounting notification value rather than the device getter",
              previewOf(0)["rows"].toList()[0].toMap()["pan"] == QStringLiteral("10.00°")
              && gimbal->mounting().azimuth() == 12);
        Q_EMIT gimbal->mountingChanged(gimbal->mounting());
        QMetaObject::invokeMethod(plans[0], "setElevation", Q_ARG(double, 42.0));
        check("QML elevation edit refreshes table", previewOf(0)["rows"].toList()[0].toMap()["tilt"] == QStringLiteral("42.00°"));
        check("preview mounting restored", gimbal->setMounting(oldMount, {}));
        QMetaObject::invokeMethod(plans[0], "setElevation", Q_ARG(double, 60.0));
    }
    // 同一世界目标切换实际型号：铭辰允许水平以下的小余量，另两台不允许。
    // 预览在离线状态直接查询型号，不经 Collector 或启动链路。
    QMetaObject::invokeMethod(plans[0], "setElevation", Q_ARG(double, -1.0));
    for (int index = 0; index < 3; ++index)
    {
        modules[7]->setProperty("gimbal", QVariant::fromValue(familyBackend(modules[index])));
        auto *selected = modules[7]->property("gimbal").value<QObject *>();
        const bool expected = selected == familyBackend(modules[1]);
        const auto preview = previewOf(0);
        check("offline task preview uses each selected model's travel rule",
              preview["reachable"].toList() == QVariantList{expected}
              && preview["order"].toList() == (expected ? QVariantList{0} : QVariantList{})
              && preview["rows"].toList()[0].toMap()["pan"].toString().contains(QStringLiteral("超行程")) == !expected
              && selected && !selected->property("isOpen").toBool() && !selected->property("holder").isValid());
    }
    QMetaObject::invokeMethod(plans[0], "setElevation", Q_ARG(double, 60.0));
    check("valid target restores preview without starting a task",
          previewOf(0)["reachable"].toList() == QVariantList{true} && !tasks[0]->property("running").toBool());
    QMetaObject::invokeMethod(plans[1], "setAzimuth", Q_ARG(int, 0), Q_ARG(double, 270.0));
    check("QML preview preserves input order without sorting", previewOf(1)["rows"].toList()[0].toMap()["worldAz"] == QStringLiteral("270.00°")
          && previewOf(1)["order"].toList() == QVariantList({0, 1, 2, 3}));
    QMetaObject::invokeMethod(plans[1], "setAzimuth", Q_ARG(int, 0), Q_ARG(double, 0.0));
    const auto namesOf = [](QObject *module, const char *property) {
        QVariantList result;
        for (auto *device : taskModules(module, property)) {
            if (device) {
                auto *core = device->property("device").value<DeviceBase *>();
                result << QVariantMap{{"name", core->displayName}, {"subtitle", core->subtitle}};
            }
        }
        return result;
    };
    const auto cards = namesOf(modules[7], "cards");
    check("same-name LidarQ cards retain distinct specification labels",
          cards[1].toMap()["name"] == cards[2].toMap()["name"]
          && cards[1].toMap()["subtitle"].toString().contains(QStringLiteral("450×200"))
          && cards[2].toMap()["subtitle"].toString().contains(QStringLiteral("640×128")));
    const auto gimbals = namesOf(modules[7], "gimbals");
    const auto deviceOptions = gimbals + cards;
    for (int i = 0; i < deviceOptions.size(); ++i)
    {
        const auto option = deviceOptions[i].toMap();
        const auto page = pages[i].toMap();
        check("every device selector receives its concrete main name and subtitle",
              !option["name"].toString().isEmpty() && !option["subtitle"].toString().isEmpty()
              && option["name"] == page["name"] && option["subtitle"] == page["subtitle"]);
    }
    check("Hfnl subtitle identifies both spectrum channels",
          cards[0].toMap()["subtitle"] == QStringLiteral("网口 · UDP · HOM|CDL"));
    auto *sim = modules[6]->findChild<SimCardDevice *>(QString(), Qt::FindDirectChildrenOnly);
    check("simulated card exposes separate mounting names and subtitles", sim && sim->mountOptions().size() == gimbals.size()
          && sim->metaObject()->indexOfProperty("mountNames") == -1);
    if (sim)
        for (int i = 0; i < gimbals.size(); ++i)
            check("mounting and task selectors use the same gimbal identity",
                  sim->mountOptions()[i].toMap()["name"] == gimbals[i].toMap()["name"]
                  && sim->mountOptions()[i].toMap()["subtitle"] == gimbals[i].toMap()["subtitle"]);

    window.resize(std::max(1440, window.minimumWidth()), 850);
    window.show();
    check("workbench respects content minimum width", QTest::qWaitForWindowExposed(&window)
          && window.width() >= window.minimumWidth());
    check("window receives the maximum page minimum width directly",
          window.property("pageMinWidth").toInt() == 961 && window.minimumWidth() >= 981);
    QTest::qWait(100);
    for (int i = 0; i < 10; ++i)
    {
        window.setProperty("currentPage", i);
        QTest::qWait(30);
        auto *root = pageRoots[i].data();
        auto *view = mainViews[i].data();
        const qreal margin = i < 7 ? 0 : 12;
        check("common page preserves each main view margin width and sidebar geometry",
              root && view && qAbs(view->mapToItem(root, QPointF()).x() - margin) < 0.01
              && qAbs(view->mapToItem(root, QPointF()).y() - margin) < 0.01
              && qAbs(view->width() - (root->width() - 401 - 2 * margin)) < 0.01
              && qAbs(view->height() - (root->height() - 2 * margin)) < 0.01
              && root->property("minimumPageWidth").toInt() == (i < 7 ? 881 : 961));
        const auto content = taskModules(modules[i], "mainPages");
        const std::array<int, 10> counts{1, 1, 1, 6, 3, 3, 4, 1, 1, 1};
        QObject *subTabs = nullptr;
        for (auto *child : visualItems<QQuickItem>(view))
            if (child->inherits("QQuickTabBar")) { subTabs = child; break; }
        check("common child tab container has every model's resident page", content.size() == counts[i]
              && subTabs && subTabs->property("visible").toBool() == (counts[i] > 1));
        QQuickItem *log = nullptr;
        for (auto *child : visualItems<QQuickItem>(root))
            if (child->property("title") == QStringLiteral("日志")
                && child->property("logSource").value<QObject *>() == modules[i]) log = child;
        bool logLast = log != nullptr;
        for (auto *section : taskModules(modules[i], "sections")) {
            auto *item = qobject_cast<QQuickItem *>(section);
            logLast = logLast && item && item->mapToItem(root, QPointF(0, item->height())).y()
                <= log->mapToItem(root, QPointF()).y() + 0.1;
        }
        check("the inherited log follows every business section", logLast);
        if (i >= 3 && i <= 6 && subTabs) {
            auto *device = familyBackend(modules[i]);
            const int spectra = i == 3 ? 2 : 1;
            for (int channel = 0; channel < spectra; ++channel) {
                auto *tab = qobject_cast<QQuickItem *>(content[channel]);
                const auto controllers = visualItems<QQuickItem>(tab, "surfaceController");
                check("native page contains one production spectrum controller", controllers.size() == 1);
                if (controllers.size() != 1) continue;
                SurfaceTestAccess chart(controllers.front());
                const char *signal = i == 3 ? (channel == 0 ? "homSpecReady" : "cdlSpecReady") : "specReady";
                const QVector<double> input{0.25, 42.5, 0.75};
                subTabs->setProperty("currentIndex", counts[i] - 1);
                QTest::qWait(30);
                const auto revision = chart.preparedCount();
                check("hidden native tab receives the actual backend signal without preparing", QMetaObject::invokeMethod(
                      device, signal, Q_ARG(QVector<double>, input)) && chart.raw() == input && chart.preparedCount() == revision);
                subTabs->setProperty("currentIndex", channel);
                check("native tab restore presents its latest input once", QTest::qWaitFor([&] {
                    return chart.latestIsPresented();
                }, 5000) && chart.preparedCount() == revision + 1);
            }
            subTabs->setProperty("currentIndex", 0);
        }
        if (i == 5 || i == 6)
            check("DAQ family page screenshot saved",
                  window.grabWindow().save(output.filePath(QString("device-%1.png").arg(i))));
    }
    const auto items = visualItems<QQuickItem>(window.contentItem());
    QList<QQuickItem *> tabs;
    for (const auto &entry : pages)
    {
        const auto row = entry.toMap();
        QQuickItem *tab = nullptr;
        for (auto *item : items)
            if (item->isVisible() && item->property("current").isValid() && item->property("statusSource").isValid()
                && item->property("name") == row["name"] && item->property("subtitle") == row["subtitle"])
            { tab = item; break; }
        tabs.append(tab);
    }
    check("all ten top tabs are visible", std::all_of(tabs.begin(), tabs.end(), [](auto *item) { return item; }));
    if (tabs.contains(nullptr)) return;
    std::array<QQuickItem *, 10> dots{};
    std::array<QObject *, 10> tooltips{};
    std::array<QColor, 10> idleColors{};
    for (int i = 0; i < 10; ++i)
    {
        for (auto *item : visualItems<QQuickItem>(tabs[i]))
            if (item->width() == 6 && item->height() == 6 && item->property("radius").toReal() == 3)
                dots[i] = item;
        for (auto *object : tabs[i]->findChildren<QObject *>())
            if (object->inherits("QQuickToolTip")) tooltips[i] = object;
        check("actual tab borrows its own status source and has a dot and tooltip", dots[i] && tooltips[i]
              && tabs[i]->property("statusSource") == pages[i].toMap()["statusSource"]);
        if (!dots[i] || !tooltips[i]) return;
        idleColors[i] = dots[i]->property("color").value<QColor>();
        const auto row = pages[i].toMap();
        const auto expected = row["name"].toString() + QStringLiteral(" · ")
            + (i < 7 ? row["subtitle"].toString() + QStringLiteral(" · 未连接") : QStringLiteral("空闲"));
        check("tab starts with the current device or task state without an initialization refresh",
              tooltips[i]->property("text").toString() == expected);
    }
    auto *theme = pageEngine ? pageEngine->singletonInstance<QObject *>("Lidar.UI", "Theme") : nullptr;
    check("tab status colors use the production theme", theme != nullptr);
    if (!theme) return;
    const auto openColor = theme->property("open").value<QColor>();
    const auto lockedColor = theme->property("locked").value<QColor>();
    const auto runningColor = theme->property("task").value<QColor>();
    const auto dotColor = [&](int i) { return dots[i]->property("color").template value<QColor>(); };
    const auto tipText = [&](int i) { return tooltips[i]->property("text").toString(); };
    qreal widest = 0;
    for (auto *tab : tabs) widest = std::max(widest, tab->implicitWidth());
    const auto commonWidth = std::ceil(widest);
    const auto equalWidths = [&] {
        return std::all_of(tabs.begin(), tabs.end(), [&](auto *tab) { return qAbs(tab->width() - commonWidth) < 0.01; });
    };
    check("all ten tabs use the widest natural content width", equalWidths());
    const auto bounds = [&](QQuickItem *item) {
        return QRectF(item->mapToItem(window.contentItem(), QPointF()), item->size());
    };
    QQuickItem *deviceLabel = nullptr, *taskLabel = nullptr;
    for (auto *item : items)
        if (item->isVisible() && bounds(item).top() < 80)
        {
            if (item->property("text") == QStringLiteral("设备")) deviceLabel = item;
            if (item->property("text") == QStringLiteral("任务")) taskLabel = item;
        }
    check("device label anchors left and task label anchors right",
          deviceLabel && taskLabel && qAbs(bounds(deviceLabel).left() - 10) < 1
          && qAbs(bounds(taskLabel).right() - (window.width() - 10)) < 1
          && bounds(deviceLabel).right() < bounds(tabs[0]).left()
          && bounds(tabs[9]).right() < bounds(taskLabel).left());
    bool separated = true;
    for (int i = 1; i < tabs.size(); ++i)
        separated = separated && bounds(tabs[i - 1]).right() <= bounds(tabs[i]).left()
                    && qAbs(bounds(tabs[i - 1]).top() - bounds(tabs[i]).top()) < 1;
    check("device and task groups share one row without overlap", separated
          && bounds(tabs[7]).left() - bounds(tabs[6]).right() >= 16);
    for (int i = 0; i < 3; ++i)
    {
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, bounds(tabs[7 + i]).center().toPoint());
        check("clicking task tab selects its own QML page", QTest::qWaitFor([&] {
            return window.property("currentPage").toInt() == 7 + i && pageRoots[7 + i]->isVisible();
        }));
        QTest::qWait(80);
        check("selecting bold tab preserves the common width", equalWidths());
        const std::array<QQuickItem *, 4> ordered{selections[i], plans[i], saves[i], runs[i]};
        bool orderedWithoutOverlap = true;
        for (int j = 1; j < static_cast<int>(ordered.size()); ++j)
            orderedWithoutOverlap = orderedWithoutOverlap && bounds(ordered[j - 1]).bottom() <= bounds(ordered[j]).top();
        check("task business sections retain selection plan save run order without overlap", orderedWithoutOverlap);
        const auto pageItems = visualItems<QQuickItem>(window.contentItem());
        for (const auto &option : deviceOptions)
        {
            const auto row = option.toMap();
            const auto fullName = row["name"].toString() + QStringLiteral(" · ") + row["subtitle"].toString();
            check("task page shows full names for gimbals and cards", std::any_of(pageItems.begin(), pageItems.end(),
                  [&](auto *item) { return item->isVisible() && item->property("text").toString() == fullName; }));
        }
        check("task page screenshot saved", window.grabWindow().save(output.filePath(QString("task-%1.png").arg(i))));
    }
    window.setProperty("currentPage", 7);
    check("returning to task preserves page settings", anglesOf(plans[0])[0] == 17.0
          && taskModules(modules[7], "pickedCards").contains(familyBackend(modules[6]))
          && modules[7]->property("save").toBool());
    if (gimbal && sim)
    {
        QSignalSpy unrelatedDot(dots[0], SIGNAL(colorChanged()));
        QSignalSpy unrelatedTip(tooltips[0], SIGNAL(textChanged()));
        sim->setMount(2);
        gimbal->open(SimGimbalConfig::panSpeedDefault, SimGimbalConfig::tiltSpeedDefault);
        sim->open();
        check("task button test devices connect and report pose", QTest::qWaitFor([&] {
            const auto now = std::chrono::system_clock::now();
            auto *history = gimbal->parent()->findChild<AngleChartItem *>();
            return gimbal->device().isOpen() && sim->device().isOpen() && history && !history->worldHistory(now, now).empty();
        }));
        check("device tabs follow live connection properties", QTest::qWaitFor([&] {
            return dotColor(2) == openColor && dotColor(6) == openColor
                && tipText(2).endsWith(QStringLiteral(" · 空闲")) && tipText(6).endsWith(QStringLiteral(" · 空闲"));
        }));
        for (int i = 0; i < 3; ++i)
        {
            modules[7 + i]->setProperty("gimbal", QVariant::fromValue(familyBackend(modules[2])));
            check("typed task selection accepts the virtual card", selectTaskCards(modules[7 + i], {familyBackend(modules[6])}));
            modules[7 + i]->setProperty("save", false);
            window.setProperty("currentPage", 7 + i);
            QCoreApplication::processEvents();
            QQuickItem *startButton = nullptr, *stopButton = nullptr;
            for (auto *item : visualItems<QQuickItem>(runs[i]))
                if (item->metaObject()->indexOfSignal("clicked()") >= 0)
                {
                    if (item->property("text") == QStringLiteral("开始")) startButton = item;
                    if (item->property("text") == QStringLiteral("停止")) stopButton = item;
                }
            const auto oldElevation = plans[i]->property("elevation");
            plans[i]->setProperty("elevation", std::numeric_limits<double>::quiet_NaN());
            QSignalSpy invalidInput(tasks[i], &TaskBase::logMessage);
            check("run section reads the latest plan and rejects invalid angles before acquiring devices", startButton
                  && QMetaObject::invokeMethod(startButton, "clicked") && !tasks[i]->running()
                  && !gimbal->device().holder().has_value() && !sim->device().holder().has_value() && invalidInput.count() == 1
                  && invalidInput.front().front().toString().contains(QStringLiteral("世界角参数无效")));
            plans[i]->setProperty("elevation", oldElevation);
            const auto validFolder = modules[7 + i]->property("saveDir");
            modules[7 + i]->setProperty("save", true);
            modules[7 + i]->setProperty("saveDir", QUrl("https://invalid.example/"));
            invalidInput.clear();
            check("QML start forwards save draft and rejects invalid folder without locking", startButton
                  && QMetaObject::invokeMethod(startButton, "clicked") && !tasks[i]->running()
                  && !gimbal->device().holder().has_value() && !sim->device().holder().has_value() && invalidInput.count() == 1
                  && invalidInput[0][0].toString().contains(QStringLiteral("保存目录不是有效的本机目录")));
            modules[7 + i]->setProperty("saveDir", validFolder);
            modules[7 + i]->setProperty("save", false);
            check("production start button passes QML world angle list into coroutine", startButton
                  && QMetaObject::invokeMethod(startButton, "clicked") && tasks[i]->running()
                  && gimbal->device().holder().has_value() && sim->device().holder().has_value());
            const auto occupied = QStringLiteral("被「%1」占用").arg(tasks[i]->displayName());
            check("task and device tabs directly show running and the real lock owner", QTest::qWaitFor([&] {
                return dotColor(7 + i) == runningColor && dotColor(2) == lockedColor && dotColor(6) == lockedColor
                    && tipText(7 + i).endsWith(QStringLiteral(" · 运行中"))
                    && tipText(2).endsWith(occupied) && tipText(6).endsWith(occupied);
            }));
            check("family stop button cancels its coroutine and releases both devices", stopButton
                  && QMetaObject::invokeMethod(stopButton, "clicked") && !tasks[i]->running()
                  && !gimbal->device().holder().has_value() && !sim->device().holder().has_value());
            check("stopping restores device and task tab state", QTest::qWaitFor([&] {
                return dotColor(7 + i) == idleColors[7 + i] && dotColor(2) == openColor && dotColor(6) == openColor
                    && tipText(7 + i).endsWith(QStringLiteral(" · 空闲"))
                    && tipText(2).endsWith(QStringLiteral(" · 空闲")) && tipText(6).endsWith(QStringLiteral(" · 空闲"));
            }));
        }
        bool startedThroughModule = false;
        const bool invokedModule = QMetaObject::invokeMethod(modules[7], "start",
            Q_RETURN_ARG(bool, startedThroughModule), Q_ARG(QVariant, QVariant::fromValue(QList<double>{17.0})),
            Q_ARG(QVariant, QVariant(60.0)));
        check("QML task entry starts the unchanged coroutine before card disconnect", invokedModule && startedThroughModule
              && QTest::qWaitFor([&] { return dotColor(7) == runningColor; }));
        QCoreApplication::processEvents();
        QSignalSpy taskFinish(tasks[0], &TaskBase::runChanged);
        sim->close();
        check("queued task finalization still updates its tab after device disconnect", QTest::qWaitFor([&] {
            return !tasks[0]->running() && !gimbal->device().holder().has_value() && taskFinish.count() > 0
                && dotColor(7) == idleColors[7] && dotColor(6) == idleColors[6] && dotColor(2) == openColor
                && tipText(7).endsWith(QStringLiteral(" · 空闲")) && tipText(6).endsWith(QStringLiteral(" · 未连接"));
        }));
        gimbal->close();
        check("disconnected gimbal tab follows the existing device state", QTest::qWaitFor([&] {
            return dotColor(2) == idleColors[2] && tipText(2).endsWith(QStringLiteral(" · 未连接"));
        }));
        check("other device tab receives no display changes from unrelated state transitions",
              unrelatedDot.isValid() && unrelatedTip.isValid() && unrelatedDot.isEmpty() && unrelatedTip.isEmpty());
    }
    QCoreApplication::processEvents();
    const auto residentItems = visualItems<QQuickItem>(window.contentItem());
    const QQmlListReference after(&window, "pages");
    bool sameModules = after.count() == modules.size();
    for (qsizetype i = 0; sameModules && i < after.count(); ++i) sameModules = after.at(i) == modules[i];
    check("live state transitions leave the QML module list unchanged", sameModules);
    for (int i = 0; i < 10; ++i)
        check("tab switches and status refreshes preserve each page and its main view identity",
              pageRoots[i] && mainViews[i] && residentItems.contains(pageRoots[i].data())
              && residentItems.contains(mainViews[i].data()));
}
