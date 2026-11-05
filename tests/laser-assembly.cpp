#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlListReference>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <LaserUdpDevice.h>
#include <Device.h>
#include <NonuniformWind2DItem.h>
#include <WindBarbItem.h>

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(argc > 1 ? QSGRendererInterface::Direct3D11 : QSGRendererInterface::Null);
    QGuiApplication app(argc, argv);
    app.setFont(QFont(QStringLiteral("Microsoft YaHei UI")));
    app.setApplicationVersion(QStringLiteral(LIDAR_VERSION_STRING));
    QQmlApplicationEngine engine;
    QQmlComponent editorCheck(&engine, QUrl::fromLocalFile(QStringLiteral(LIDAR_WORKBENCH_FILE))
        .resolved(QUrl(QStringLiteral("../tests/editor-submit.qml"))));
    std::unique_ptr<QObject> editor(editorCheck.create());
    QVariant passed;
    if (!editor || !QMetaObject::invokeMethod(editor.get(), "verifyBehavior", Q_RETURN_ARG(QVariant, passed))
        || !passed.toBool()) { qCritical() << editorCheck.errors() << "editor submission failed"; return 18; }
    editor.reset();
    engine.load(QUrl::fromLocalFile(QStringLiteral(LIDAR_WORKBENCH_FILE)));
    if (engine.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return 2;
    QQmlListReference devices(window, "devicePages"), tasks(window, "taskPages");
    QQmlListReference gimbals(window, "gimbals"), cards(window, "cards");
    auto *acquisition = window->findChild<QQuickWindow *>("acquisitionWindow");
    auto *serial = window->findChild<QQuickWindow *>("serialWindow");
    auto *network = window->findChild<QQuickWindow *>("networkWindow");
    if (!acquisition || !serial || !network) return 3;
    QQmlListReference daqPages(acquisition, "devicePages"), serialPages(serial, "devicePages"), networkPages(network, "devicePages");
    if (devices.count() != 3 || tasks.count() != 3 || gimbals.count() != 3 || cards.count() != 7
        || daqPages.count() != 7 || serialPages.count() != 2 || networkPages.count() != 2) return 4;
    const QList<QStringList> expected = {
        {"McztModule", "SqafModule", "SimGimbalModule"},
        {"HfnlModule", "LidarQ450Module", "LidarQ640Module", "Cdl5FourKModule", "Cdl5FiveKModule", "Cdl5TenKModule", "SimCardModule"},
        {"LaserModule", "Tcm232Module"}, {"LaserUdpModule", "Tcm232UdpModule"}};
    const QList<QQuickWindow *> windows = {window, acquisition, serial, network};
    QSet<QObject *> backends;
    for (qsizetype group = 0; group < windows.size(); ++group) {
        QQmlListReference pages(windows[group], "devicePages");
        for (int page = 0; page < pages.count(); ++page) {
            if (pages.at(page)->objectName() != expected[group][page]) return 5;
            auto *state = qvariant_cast<QObject *>(pages.at(page)->property("deviceState"));
            if (!state || !state->property("isOpen").isValid() || state->property("isOpen").toBool() || backends.contains(state)) return 6;
            backends.insert(state);
        }
    }
    auto *laser = qobject_cast<Rayshining::LaserUdpDevice *>(qmlAttachedPropertiesObject<Rayshining::LaserUdpDevice>(networkPages.at(0)));
    if (!laser || laser->isOpen() || laser->parent() != networkPages.at(0)) return 6;
    for (int model = 0; model < 3; ++model) {
        const auto &config = Cdl5::Configurations[model];
        const auto ranges = Cdl5::gateRanges(config.profile, false, config.rows);
        for (int channel = 0; channel < 3; ++channel) {
            auto *radial = daqPages.at(model + 3)->findChild<QObject *>(QString("radialADC%1").arg(channel));
            if (!radial) return 16;
            for (const auto &name : {"windSpeed", "cnr"}) {
                auto *plot = radial->findChild<NonuniformWind2DItem *>(name);
                if (!plot) return 16;
                for (int gate : {199, 200, 210, config.rows - 1}) {
                    plot->applyHover(ranges[gate]);
                    if (!plot->hover() || plot->hover()->at != ranges[gate]
                        || !plot->hover()->text.contains("0.000")) return 17;
                }
                plot->clearHover();
            }
        }
    }
    auto *cdlPage = daqPages.at(5);
    auto *cdl5 = qobject_cast<Cdl5TenKDevice *>(qmlAttachedPropertiesObject<Cdl5TenKDevice>(cdlPage));
    if (!cdl5 || cdl5->parent() != cdlPage || cards.at(5) != cdl5 || cdl5->device().isOpen()) return 9;
    if (QQmlListReference(cdlPage, "mainPages").count() != 9) return 10;
    for (int t = 0; t < tasks.count(); ++t) {
        QQmlListReference registered(tasks.at(t), "cards"), turns(tasks.at(t), "gimbals");
        if (registered.count() != cards.count() || turns.count() != gimbals.count()) return 11;
        for (int c = 0; c < cards.count(); ++c)
            if (registered.at(c) != cards.at(c)) return 11;
        for (int g = 0; g < gimbals.count(); ++g)
            if (turns.at(g) != gimbals.at(g)) return 11;
    }
    DAQDeviceBase *family = cdl5;
    const auto prototype = family->collectorFor(1, {});
    if (!std::dynamic_pointer_cast<const Cdl5TenKCollector>(prototype) || prototype->settled()) return 12;
    for (int channel = 0; channel < 3; ++channel) {
        auto *radial = cdlPage->findChild<QObject *>(QString("radialADC%1").arg(channel));
        auto *barbs = cdlPage->findChild<NonuniformWindBarbItem *>(QString("barbsADC%1").arg(channel));
        if (!radial || !barbs || !radial->findChild<NonuniformWind2DItem *>("windSpeed")
            || !radial->findChild<NonuniformWind2DItem *>("cnr")) return 13;
        Q_EMIT cdl5->radialReady(channel, {0, 15, 3000, 12000}, {1, 2, 3, 4}, {-9, -8, -7, -6}, true);
        const NonuniformVerticalWindProfilePtr column = std::make_shared<const NonuniformVerticalWindProfileUnit>(
            NonuniformVerticalWindProfileUnit{std::chrono::system_clock::now(), {0, 8, 1500}, {{1,2,0},{3,4,0},{5,6,0}}});
        Q_EMIT cdl5->profileReady(channel, column);
        engine.collectGarbage();
        if (column.use_count() != 2) return 15; // 仅目标通道的常驻风羽历史保留这一列。
    }
    for (auto *view : windows) { view->setWidth(1440); view->setHeight(900); }
    QTimer pages;
    int pageIndex = 0;
    QObject::connect(&pages, &QTimer::timeout, &app, [&] {
        for (auto *view : windows) {
            const auto count = QQmlListReference(view, "pages").count();
            view->setProperty("currentPage", pageIndex % count);
        }
        ++pageIndex;
        if (argc > 1 && pageIndex == 2)
            QTimer::singleShot(300, &app, [&] {
                if (!network->grabWindow().save(QString::fromLocal8Bit(argv[1]) + "-tcm232.png")) app.exit(7);
            });
    });
    pages.start(800);
    QTimer sample;
    int i = 0;
    QObject::connect(&sample, &QTimer::timeout, &app, [&] {
        const double x = ++i * 0.15;
        Q_EMIT laser->telemetryReady(std::chrono::system_clock::now(), Rayshining::Module::Seed,
            {{"laserTemperature", 30 + std::sin(x)}, {"mcuTemperature", 40 + std::cos(x)},
             {"pa1Current", 3 + std::sin(x) * 0.2}, {"pa2Current", 2 + std::cos(x) * 0.3},
             {"pa3Current", 1 + std::sin(x) * 0.3}, {"sdCurrent", 0.03 + std::sin(x) * 0.005},
             {"voltage", 24 + std::cos(x) * 0.1}, {"pztOffset", 2 + std::cos(x) * 0.1}});
        for (int channel = 0; channel < 3; ++channel) {
            QVector<double> spectrum(Cdl5TenKCollector::Points);
            for (int row = 0; row < Cdl5TenKCollector::Rows; ++row)
                for (int bin = 0; bin < Cdl5TenKCollector::Columns; ++bin) {
                    const double f = (bin - (42.0 + channel * 15.0)) / 9.0;
                    const double r = (row - 200.0) / 100.0;
                    spectrum[row * Cdl5TenKCollector::Columns + bin] = 1.0 + (100 + 10 * std::sin(x)) * std::exp(-f*f-r*r);
                }
            Q_EMIT cdl5->spectrumReady(channel, spectrum);
        }
    });
    if (argc > 1) sample.start(100); // 演示数据仅用于截图，不进入生产程序。
    QTimer::singleShot(8000, &app, [&] {
        if (argc > 1) {
            for (auto *view : windows) {
                if (!view->grabWindow().save(QString::fromLocal8Bit(argv[1]) + "-" + view->objectName() + ".png")) {
                    app.exit(7); return;
                }
            }
        }
        for (const auto *state : backends)
            if (state->property("isOpen").toBool()) { app.exit(8); return; }
        std::cout << "14 devices in 4 windows, 3 tasks, all 3 GMB and 7 DAQ families registered in every task, unique backends, 9 flat ADC chart pages, nonuniform chart types and data, 8 second smoke passed\n";
        app.quit();
    });
    return app.exec();
}
