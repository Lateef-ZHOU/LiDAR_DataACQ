// 加载生产 Workbench，验证精简装配、自动连接、可调累积、三个任务与真实落盘。
#include <cmath>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlListReference>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include "Device/DAQ/Sim/SimCardDevice.h"
#include "Device/GMB/Sim/SimGimbalDevice.h"
#include "Task/TaskBase.h"
#include "UI/Chart/AngleChartItem.h"
#include "../../prototypes/surface_test_access.h"

#include "../sim-runtime/probe.h"

namespace {
QObject *button(QObject *root, const QString &text)
{
    for (auto *child : root->findChildren<QObject *>())
        if (child->property("text").toString() == text && child->metaObject()->indexOfSignal("clicked()") >= 0)
            return child;
    return nullptr;
}
bool click(QObject *root, const QString &text)
{
    auto *item = button(root, text);
    return item && item->property("enabled").toBool() && QMetaObject::invokeMethod(item, "clicked");
}
QStringList files(const QString &root, const QString &filter)
{
    QStringList result;
    QDirIterator it(root, {filter}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) result.append(it.next());
    return result;
}
}

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
#endif
    auto format = QSurfaceFormat::defaultFormat();
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);
    QGuiApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setApplicationVersion(QStringLiteral("1.1.3-sim"));
    if (argc == 3 && QString::fromLocal8Bit(argv[2]) == "--runtime")
        return runtimeProbe(QString::fromLocal8Bit(argv[1]));
    if (argc != 2) return 2;
    const QDir output(QDir(QString::fromLocal8Bit(argv[1])).absolutePath());
    if (!output.mkpath(".")) return 2;
    QJsonArray checks;
    int failures = 0;
    const auto check = [&](const char *name, bool ok) {
        checks.append(QJsonObject{{"name", QLatin1String(name)}, {"passed", ok}});
        qInfo() << (ok ? "PASS" : "FAIL") << name;
        if (!ok) ++failures;
    };
    output.mkpath("boot");
    output.mkpath("data");
    output.mkpath("after-start");
    if (!QDir::setCurrent(output.filePath("boot"))) return 2;
    QQmlApplicationEngine engine;
    engine.loadFromModule("Lidar", "Workbench");
    if (engine.rootObjects().isEmpty()) return 2;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return 2;
    const QQmlListReference pages(window, "pages");
    check("two devices and three task pages", pages.count() == 5);
    auto *gimbalModule = window->findChild<QObject *>("SimGimbalModule");
    auto *cardModule = window->findChild<QObject *>("SimCardModule");
    if (!gimbalModule || !cardModule) return 2;
    QPointer<SimGimbalDevice> gimbal = gimbalModule->findChild<SimGimbalDevice *>();
    QPointer<SimCardDevice> card = cardModule->findChild<SimCardDevice *>();
    if (!gimbal || !card) return 2;
    check("only two device backends created", window->findChildren<DeviceBase *>().size() == 2);
    check("automatic connection", QTest::qWaitFor([&] { return gimbal->isOpen() && card->isOpen(); }, 5000));
    check("gimbal has no connection section", QQmlListReference(gimbalModule, "sections").count() == 2
          && !button(gimbalModule, QStringLiteral("连接")));
    check("card has wind settings without connection controls",
          QQmlListReference(cardModule, "sections").count() == 2 && !button(cardModule, QStringLiteral("连接"))
          && card->mountOptions().size() == 1);
    auto *history = gimbalModule->findChild<AngleChartItem *>();
    check("automatic angle history is available", QTest::qWaitFor([&] {
        const auto now = std::chrono::system_clock::now();
        return history && !history->worldHistory(now, now).empty();
    }, 5000));
    gimbalModule->setProperty("panSpeed", 120.0);
    gimbalModule->setProperty("tiltSpeed", 120.0);
    check("simulation accepts speed update", gimbal->setSpeeds(120, 120));
    QSignalSpy spectra(card, &SimCardDevice::specReady);
    QSignalSpy profiles(card, &SimCardDevice::profileReady);
    check("single-card test commands removed", card->metaObject()->indexOfMethod("startTest(int,bool,QUrl)") == -1
          && card->metaObject()->indexOfMethod("cancelTest()") == -1
          && !button(cardModule, QStringLiteral("开始采集")) && !button(cardModule, QStringLiteral("停止采集")));
    check("card carries no acquisition or save drafts", cardModule->metaObject()->indexOfProperty("accum") == -1
          && cardModule->metaObject()->indexOfProperty("save") == -1 && cardModule->metaObject()->indexOfProperty("saveDir") == -1);
    auto *fixedModule = window->findChild<QObject *>("FixedTaskModule");
    if (!fixedModule || !QDir::setCurrent(output.filePath("data"))) return 2;
    auto *fixedBackend = fixedModule->findChild<TaskBase *>();
    // 通过生产任务按钮验证 N 秒累积；保存没有 UI 参数，必须在启动时取进程当前目录。
    for (const int seconds : {1, 2}) {
        check("task accumulation editable", fixedModule->setProperty("accum", seconds));
        const auto before = spectra.count();
        check("fixed task start button", click(fixedModule, QStringLiteral("开始")));
        check("fixed task reaches acquisition", QTest::qWaitFor([&] {
            return fixedBackend->property("phaseText").toString() == QStringLiteral("采集中");
        }, 8000));
        QElapsedTimer elapsed;
        elapsed.start();
        QDir::setCurrent(output.filePath("after-start"));
        const bool received = QTest::qWaitFor([&] { return spectra.count() > before; }, seconds * 1000 + 7000);
        check("frame arrives after requested window", received && elapsed.elapsed() >= seconds * 1000 - 150);
        check("task stop button", click(fixedModule, QStringLiteral("停止")));
        QDir::setCurrent(output.filePath("data"));
        if (received) {
            const auto values = spectra.last().first().value<QVector<double>>();
            check("complete finite double spectrum", values.size() == 450 * 200
                  && std::all_of(values.cbegin(), values.cend(), [](double x) { return std::isfinite(x) && x >= 0; }));
        }
        check("task cancellation releases lock", !card->isLocked());
        QTest::qWait(200);
    }

    const char *taskNames[] = {"FixedTaskModule", "CycleTaskModule", "SnakeTaskModule"};
    const int requiredFrames[] = {1, 4, 7};
    const int requiredProfiles[] = {0, 1, 2};
    for (int i = 0; i < 3; ++i) {
        auto *module = window->findChild<QObject *>(QLatin1String(taskNames[i]));
        if (!module) return 2;
        auto *task = module->findChild<TaskBase *>();
        auto *plan = module->property("planPage").value<QObject *>();
        if (!task || !plan) return 2;
        check("task automatically selects virtual devices",
              module->property("gimbal").value<QObject *>() == gimbalModule
              && QQmlListReference(module, "pickedCards").count() == 1
              && QQmlListReference(module, "pickedCards").at(0) == cardModule);
        check("task keeps only plan and run sections", QQmlListReference(module, "sections").count() == 2);
        check("task exposes no save switch or directory", module->metaObject()->indexOfProperty("save") == -1
              && module->metaObject()->indexOfProperty("saveDir") == -1);
        check("task accumulation editable", module->setProperty("accum", 1));
        const auto before = spectra.count();
        const auto beforeProfiles = profiles.count();
        check("task start button uses existing plan", click(module, QStringLiteral("开始")) && task->running());
        if (i == 0) {
            auto *other = window->findChild<QObject *>("CycleTaskModule");
            click(other, QStringLiteral("开始"));
            check("another task cannot acquire busy devices", !other->findChild<TaskBase *>()->running());
        }
        check("task completes required beams and wind inversion", QTest::qWaitFor([&] {
            return spectra.count() >= before + requiredFrames[i] && profiles.count() >= beforeProfiles + requiredProfiles[i];
        }, 55000));
        check("task stop releases both devices", click(module, QStringLiteral("停止"))
              && QTest::qWaitFor([&] { return !task->running() && !gimbal->isLocked() && !card->isLocked(); }, 2000));
        check("plan remains the same instance", module->property("planPage").value<QObject *>() == plan);
    }
    check("all three outputs saved", QTest::qWaitFor([&] {
        return files(output.filePath("data/Rawspec"), "*.bin").size() >= 14
            && files(output.filePath("data/Radialwind"), "*.txt").size() >= 14
            && files(output.filePath("data/Windprofile"), "*.txt").size() >= 3;
    }, 5000));
    check("launch directory is fixed despite later cwd changes", !QDir(output.filePath("after-start/Rawspec")).exists()
          && !QDir(output.filePath("boot/Rawspec")).exists());
    bool validFiles = true;
    for (const auto &name : files(output.filePath("data/Rawspec"), "*.bin")) {
        QFile file(name);
        validFiles &= file.size() == 450 * 200 * 8;
    }
    check("saved spectrum uses full double frame size", validFiles);
    window->setProperty("currentPage", 1);
    check("hidden surface presents latest data after page switch", QTest::qWaitFor([&] {
        auto *surface = cardModule->findChild<SurfaceItem *>();
        return surface && surface->surface().revision > 0 && surface->stats()->revision.load() == surface->surface().revision;
    }, 5000));
    for (int i = 0; i < 5; ++i) {
        window->setProperty("currentPage", i);
        QTest::qWait(300);
        check("rendered page screenshot", window->grabWindow().save(output.filePath(QString("page-%1.png").arg(i))));
    }
    auto *fixed = window->findChild<QObject *>("FixedTaskModule");
    check("task active before shutdown", click(fixed, QStringLiteral("开始")) && gimbal->isLocked());
    delete window;
    check("page teardown destroys both auto-connected backends safely", !gimbal && !card);
    QFile result(output.filePath("result.json"));
    if (!result.open(QIODevice::WriteOnly)) return 2;
    result.write(QJsonDocument(QJsonObject{{"checks", checks}, {"failures", failures}}).toJson());
    return failures ? 1 : 0;
}
