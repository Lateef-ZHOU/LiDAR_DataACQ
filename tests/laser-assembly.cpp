#include "WindField.h"
#include <optional>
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
#include <Wind2DItem.h>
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
    if (devices.count() != 4 || tasks.count() != 3 || gimbals.count() != 1 || cards.count() != 1) return 4;
    if (!window->findChildren<QQuickWindow *>().isEmpty()) return 3;
    const QList<QStringList> expected = {{"McztModule", "Cdl5Module", "Tcm232UdpModule", "LaserUdpModule"}};
    const QList<QQuickWindow *> windows = {window};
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
    auto *laser = qobject_cast<Rayshining::LaserUdpDevice *>(qmlAttachedPropertiesObject<Rayshining::LaserUdpDevice>(devices.at(3)));
    if (!laser || laser->isOpen() || laser->parent() != devices.at(3)) return 6;
    {
        const int steps[] = {6, 15, 30};
        QQmlListReference plots(devices.at(1), "mainPages");
        if (plots.count() != 9) return 10;
        for (int channel = 0; channel < 3; ++channel) {
            const int step = steps[channel];
            const QString prefix = QStringLiteral("%1m·").arg(step);
            for (int plot = 0; plot < 3; ++plot)
                if (!plots.at(3 * channel + plot)->property("title").toString().startsWith(prefix)) return 10;
            auto *radial = devices.at(1)->findChild<QObject *>(QString("radialADC%1").arg(channel));
            if (!radial) return 16;
            for (const auto &name : {"windSpeed", "cnr"}) {
                auto *plot = radial->findChild<Wind2DItem *>(name);
                if (!plot) return 16;
                // 纵轴视口单位是门格：第 k 门的格心 k+½，读数为斜距 起点 + k·门宽。
                for (int gate : {0, 199, 200, 210, Cdl5::Rows - 1}) {
                    plot->applyHover(gate + 0.5);
                    if (!plot->hover() || !plot->hover()->text.contains(QStringLiteral("%1 m").arg(gate * step))
                        || !plot->hover()->text.contains("0.000")) return 17;
                }
                plot->clearHover();
            }
        }
    }
    auto *cdlPage = devices.at(1);
    auto *cdl5 = qobject_cast<Cdl5Device *>(qmlAttachedPropertiesObject<Cdl5Device>(cdlPage));
    if (!cdl5 || cdl5->parent() != cdlPage || cards.at(0) != cdl5 || cdl5->device().isOpen()) return 9;
    for (int t = 0; t < tasks.count(); ++t) {
        QQmlListReference registered(tasks.at(t), "cards"), turns(tasks.at(t), "gimbals");
        if (registered.count() != cards.count() || turns.count() != gimbals.count()) return 11;
        for (int c = 0; c < cards.count(); ++c)
            if (registered.at(c) != cards.at(c)) return 11;
        for (int g = 0; g < gimbals.count(); ++g)
            if (turns.at(g) != gimbals.at(g)) return 11;
    }
    if (!dynamic_cast<DAQFamily *>(cdl5) || std::make_shared<Cdl5Collector>(*cdl5->paramsFor(1, std::nullopt, std::nullopt, {}, false))->settled()) return 12;
    for (int channel = 0; channel < 3; ++channel) {
        auto *radial = cdlPage->findChild<QObject *>(QString("radialADC%1").arg(channel));
        auto *barbs = cdlPage->findChild<WindBarbChart *>(QString("barbsADC%1").arg(channel));
        if (!radial || !barbs || !radial->findChild<Wind2DItem *>("windSpeed")
            || !radial->findChild<Wind2DItem *>("cnr")) return 13;
        const auto gates = std::make_shared<const LinearArray<double>>(Cdl5::RangeStartM, Cdl5::GateSpacingM[channel], std::vector<double>(Cdl5::Rows, 1));
        Q_EMIT cdl5->radialReady(channel, gates, gates);
    }
    Cdl5Profiles profiles;
    std::apply([](auto &...column) {
        ((column = [] {
            using Frame = std::remove_const_t<typename std::remove_reference_t<decltype(column)>::element_type>;
            auto frame = std::make_shared<Frame>(std::chrono::system_clock::now(), 30.0);
            frame->fill(LinAlg::Vec3{3, 4, 1});
            return frame;
        }()), ...);
    }, profiles);
    Q_EMIT cdl5->profilesReady(profiles);
    engine.collectGarbage();
    if (!std::apply([](const auto &...column) { return ((column.use_count() == 2) && ...); }, profiles)) return 15;
    // 每个图只留自己的原帧，不能将完整三通道元组留在历史里。

    for (auto *view : windows) { view->setWidth(1440); view->setHeight(900); }
    QTimer pages;
    int pageIndex = 0;
    QObject::connect(&pages, &QTimer::timeout, &app, [&] {
        for (auto *view : windows) {
            const auto count = QQmlListReference(view, "pages").count();
            view->setProperty("currentPage", pageIndex % count);
        }
        ++pageIndex;
        if (argc > 1 && pageIndex == 3)
            QTimer::singleShot(300, &app, [&] {
                if (!window->grabWindow().save(QString::fromLocal8Bit(argv[1]) + "-tcm232.png")) app.exit(7);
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
            auto spectrum = std::make_shared<LinearArray2D<double>>(Cdl5::Rows, Cdl5::Columns, Cdl5::RangeStartM, Cdl5::GateSpacingM[channel],
                                           Cdl5::FirstBin * Cdl5::BinMHz, Cdl5::BinMHz,
                                           std::vector<double>(Cdl5Collector::Points));
            for (int row = 0; row < Cdl5::Rows; ++row)
                for (int bin = 0; bin < Cdl5::Columns; ++bin) {
                    const double f = (bin - (42.0 + channel * 15.0)) / 9.0;
                    const double r = (row - 200.0) / 100.0;
                    (*spectrum)[row * Cdl5::Columns + bin] = 1.0 + (100 + 10 * std::sin(x)) * std::exp(-f*f-r*r);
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
        std::cout << "4 devices in 1 window, 3 tasks, 1 GMB and 1 DAQ family registered in every task, unique backends, 9 flat 6/15/30 m chart pages, uniform chart types and data, 8 second smoke passed\n";
        app.quit();
    });
    return app.exec();
}
