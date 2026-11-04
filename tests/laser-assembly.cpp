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
    engine.load(QUrl::fromLocalFile(QStringLiteral(LIDAR_WORKBENCH_FILE)));
    if (engine.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return 2;
    QQmlListReference devices(window, "devicePages"), tasks(window, "taskPages");
    QQmlListReference gimbals(window, "gimbals"), cards(window, "cards");
    if (devices.count() != 5 || tasks.count() != 3 || gimbals.count() != 1 || cards.count() != 2) return 3;
    if (devices.at(0)->objectName() != "McztModule" || devices.at(1)->objectName() != "HfnlModule"
        || devices.at(2)->objectName() != "Cdl5TenKModule" || devices.at(3)->objectName() != "LaserUdpModule"
        || devices.at(4)->objectName() != "Tcm232UdpModule") return 4;
    for (QObject *object : window->findChildren<QObject *>()) {
        const QByteArray type(object->metaObject()->className());
        if (type == "SqafDevice" || type == "SimGimbalDevice" || type == "SimCardDevice"
            || type.contains("LidarQ450") || type.contains("LidarQ640")) return 5;
    }
    auto *laser = qobject_cast<Rayshining::LaserUdpDevice *>(qmlAttachedPropertiesObject<Rayshining::LaserUdpDevice>(devices.at(3)));
    if (!laser || laser->isOpen() || laser->parent() != devices.at(3)) return 6;
    auto *cdl5 = qobject_cast<Cdl5TenKDevice *>(qmlAttachedPropertiesObject<Cdl5TenKDevice>(devices.at(2)));
    if (!cdl5 || cdl5->parent() != devices.at(2) || cards.at(1) != cdl5 || cdl5->device().isOpen()) return 9;
    if (QQmlListReference(devices.at(2), "mainPages").count() != 9) return 10;
    for (int t = 0; t < tasks.count(); ++t) {
        QQmlListReference registered(tasks.at(t), "cards");
        if (registered.count() != 2 || registered.at(0) != cards.at(0) || registered.at(1) != cdl5) return 11;
    }
    DAQDeviceBase *family = cdl5;
    const auto prototype = family->collectorFor(1, {});
    if (!std::dynamic_pointer_cast<const Cdl5TenKCollector>(prototype) || prototype->settled()) return 12;
    for (int channel = 0; channel < 3; ++channel) {
        auto *radial = devices.at(2)->findChild<QObject *>(QString("radialADC%1").arg(channel));
        auto *barbs = devices.at(2)->findChild<NonuniformWindBarbItem *>(QString("barbsADC%1").arg(channel));
        if (!radial || !barbs || !radial->findChild<NonuniformWind2DItem *>("windSpeed")
            || !radial->findChild<NonuniformWind2DItem *>("cnr")) return 13;
        Q_EMIT cdl5->radialReady(channel, {0, 15, 3000, 12000}, {1, 2, 3, 4}, {-9, -8, -7, -6}, true);
        const NonuniformVerticalWindProfilePtr column = std::make_shared<const NonuniformVerticalWindProfileUnit>(
            NonuniformVerticalWindProfileUnit{std::chrono::system_clock::now(), {0, 8, 1500}, {{1,2,0},{3,4,0},{5,6,0}}});
        Q_EMIT cdl5->profileReady(channel, column);
        engine.collectGarbage();
        if (column.use_count() != 2) return 15; // 仅目标通道的常驻风羽历史保留这一列。
    }
    window->setWidth(1440); window->setHeight(900); window->setProperty("currentPage", 2);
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
        if (argc > 1 && !window->grabWindow().save(QString::fromLocal8Bit(argv[1]))) { app.exit(7); return; }
        if (laser->isOpen() || cdl5->device().isOpen()) { app.exit(8); return; }
        std::cout << "5 devices, 3 tasks, both DAQ families registered in every task, unique backends, 9 flat ADC chart pages, nonuniform chart types and data, 8 second smoke passed\n";
        app.quit();
    });
    return app.exec();
}
