#pragma once
#include "../surface_test_access.h"
#include "Workbench/Workbench.h"
#include <QMetaProperty>
#include <QQuickWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <array>
#include <cmath>

// 检查真实页面装配、切页和顶部几何，不为生产组件添加测试接口。
template<class Check>
void checkWorkbench(Workbench &workbench, QQuickWindow &window, const QDir &output, Check check)
{
    const auto pages = workbench.pages();
    check("workbench has seven devices and three tasks", pages.size() == 10 && workbench.statuses().size() == 10);
    if (pages.size() != 10) return;
    std::array<TaskBase *, 3> tasks{};
    const QStringList names{QStringLiteral("单轴采集"), QStringLiteral("环形四轴"), QStringLiteral("蛇形四轴")};
    for (int i = 0; i < 3; ++i)
    {
        const auto row = pages[7 + i].toMap();
        tasks[i] = qobject_cast<TaskBase *>(row["props"].toMap()["task"].value<QObject *>());
        check("task page title and fixed kind match", row["kind"] == "task" && row["name"] == names[i]
              && tasks[i] && tasks[i]->viewQml() == row["props"].toMap()["viewQml"].toUrl()
              && tasks[i]->planQml() == row["props"].toMap()["planQml"].toUrl()
              && tasks[i]->property("beamCount").toInt() == (i == 0 ? 1 : 4));
        if (!tasks[i]) return;
        const auto property = tasks[i]->metaObject()->property(tasks[i]->metaObject()->indexOfProperty("beamCount"));
        check("task kind is constant and old selector API is absent", property.isConstant() && !property.isWritable()
              && tasks[i]->metaObject()->indexOfProperty("shape") == -1
              && tasks[i]->metaObject()->indexOfProperty("logSource") == -1);
    }
    check("task pages own separate runtimes and logs",
          qobject_cast<FixedTask *>(tasks[0]) && qobject_cast<CycleTask *>(tasks[1]) && qobject_cast<SnakeTask *>(tasks[2]));
    tasks[0]->pickGimbal(2);
    tasks[0]->setCardPicked(3, true);
    QMetaObject::invokeMethod(tasks[0], "setAzimuth", Q_ARG(int, 0), Q_ARG(double, 17.0));
    tasks[0]->setProperty("save", true);
    check("task selections and settings stay independent",
          !tasks[1]->property("cards").toList()[3].toMap()["picked"].toBool()
          && tasks[1]->property("gimbals").toList()[0].toMap()["picked"].toBool()
          && tasks[1]->property("azimuths").toList()[0].toDouble() == 0.0 && !tasks[1]->property("save").toBool()
          && !tasks[2]->property("save").toBool());
    const auto cards = tasks[0]->property("cards").toList();
    check("same-name LidarQ cards retain distinct specification labels",
          cards[1].toMap()["name"] == cards[2].toMap()["name"]
          && cards[1].toMap()["subtitle"].toString().contains(QStringLiteral("450×200"))
          && cards[2].toMap()["subtitle"].toString().contains(QStringLiteral("640×128")));
    const auto gimbals = tasks[0]->property("gimbals").toList();
    const auto deviceOptions = gimbals + cards;
    for (int i = 0; i < deviceOptions.size(); ++i)
    {
        const auto option = deviceOptions[i].toMap();
        const auto page = pages[i].toMap();
        check("every device selector receives its concrete main name and subtitle",
              !option["name"].toString().isEmpty() && !option["subtitle"].toString().isEmpty()
              && option["name"] == page["name"] && option["subtitle"] == page["subtitle"]);
        check("device tooltip includes its subtitle", workbench.statuses()[i].toMap()["tip"].toString()
              .contains(option["name"].toString() + QStringLiteral(" · ") + option["subtitle"].toString()));
    }
    check("Hfnl subtitle identifies both spectrum channels",
          cards[0].toMap()["subtitle"] == QStringLiteral("网口 · UDP · HOM|CDL"));
    auto *sim = qobject_cast<SimCardDevice *>(pages[6].toMap()["props"].toMap()["device"].value<QObject *>());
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
    QTest::qWait(100);
    const auto items = visualItems<QQuickItem>(window.contentItem());
    QList<QQuickItem *> tabs;
    for (const auto &entry : pages)
    {
        const auto row = entry.toMap();
        QQuickItem *tab = nullptr;
        for (auto *item : items)
            if (item->isVisible() && item->property("current").isValid() && item->property("status").isValid()
                && item->property("name") == row["name"] && item->property("subtitle") == row["subtitle"])
            { tab = item; break; }
        tabs.append(tab);
    }
    check("all ten top tabs are visible", std::all_of(tabs.begin(), tabs.end(), [](auto *item) { return item; }));
    if (tabs.contains(nullptr)) return;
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
        check("clicking task tab selects its own page", QTest::qWaitFor([&] { return workbench.currentPage() == 7 + i; }));
        QTest::qWait(80);
        check("selecting bold tab preserves the common width", equalWidths());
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
    workbench.setCurrentPage(7);
    check("returning to task preserves page settings", tasks[0]->property("azimuths").toList()[0].toDouble() == 17.0
          && tasks[0]->property("cards").toList()[3].toMap()["picked"].toBool()
          && tasks[0]->property("save").toBool());
}
