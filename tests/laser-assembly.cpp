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
#include <Rayshining/LaserUdpDevice.h>
#include <Cdl5/Device.h>
#include <UI/Chart/NonuniformWind2DItem.h>
#include <UI/Chart/WindBarbItem.h>

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(argc > 1 ? QSGRendererInterface::Direct3D11 : QSGRendererInterface::Null);
    QGuiApplication app(argc, argv);
    app.setFont(QFont(QStringLiteral("Microsoft YaHei UI")));
    app.setApplicationVersion(QStringLiteral("2.0.0"));
    QQmlApplicationEngine engine;
    engine.load(QUrl::fromLocalFile(QStringLiteral(LIDAR_WORKBENCH_FILE)));
    if (engine.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return 2;
    QQmlListReference devices(window, "devicePages"), tasks(window, "taskPages");
    QQmlListReference gimbals(window, "gimbals"), cards(window, "cards");
    if (devices.count() != 4 || tasks.count() != 3 || gimbals.count() != 1 || cards.count() != 2) return 3;
    if (devices.at(0)->objectName() != "McztModule" || devices.at(1)->objectName() != "HfnlModule"
        || devices.at(2)->objectName() != "Cdl5Module" || devices.at(3)->objectName() != "LaserUdpModule") return 4;
    for (QObject *object : window->findChildren<QObject *>()) {
        const QByteArray type(object->metaObject()->className());
        if (type == "SqafDevice" || type == "SimGimbalDevice" || type == "SimCardDevice"
            || type.contains("LidarQ450") || type.contains("LidarQ640")) return 5;
    }
    auto *laser = qobject_cast<Rayshining::LaserUdpDevice *>(qmlAttachedPropertiesObject<Rayshining::LaserUdpDevice>(devices.at(3)));
    if (!laser || laser->isOpen() || laser->parent() != devices.at(3)) return 6;
    auto *cdl5 = qobject_cast<Cdl5Device *>(qmlAttachedPropertiesObject<Cdl5Device>(devices.at(2)));
    if (!cdl5 || cdl5->parent() != devices.at(2) || cards.at(1) != cdl5 || cdl5->device().isOpen()) return 9;
    if (QQmlListReference(devices.at(2), "mainPages").count() != 3) return 10;
    for (int t = 0; t < tasks.count(); ++t) {
        QQmlListReference registered(tasks.at(t), "cards");
        if (registered.count() != 2 || registered.at(0) != cards.at(0) || registered.at(1) != cdl5) return 11;
    }
    DAQDeviceBase *family = cdl5;
    const auto prototype = family->collectorFor(1, {});
    if (!std::dynamic_pointer_cast<const Cdl5ActiveCollector>(prototype) || prototype->settled()) return 12;
    // 使用主程序同一组固定库验证新类型登记，不把合成物理数据接到实卡页面。
    QQmlComponent nonuniformComponent(&engine);
    nonuniformComponent.setData(R"QML(
import QtQuick
import Lidar.Charts
Item {
    width: 800; height: 600
    NonuniformWind2DView {
        width: 800; height: 300
        specification: ({windMin: -30, windMax: 30, cnrMin: -30, cnrMax: 30,
                         rangeMinimum: 0, rangeMaximum: 1500})
    }
    NonuniformWindBarbItem {
        objectName: "nonuniformBarbs"; y: 300; width: 800; height: 300
        configuration: ({heightBins: 1, windowSeconds: 120, columnSeconds: 1, maxHeight: 1500})
    }
})QML", QUrl());
    std::unique_ptr<QObject> nonuniform(nonuniformComponent.create());
    if (!nonuniform) { std::cerr << nonuniformComponent.errorString().toStdString(); return 13; }
    auto *wind = nonuniform->findChild<NonuniformWind2DItem *>("windSpeed");
    auto *cnr = nonuniform->findChild<NonuniformWind2DItem *>("cnr");
    auto *barbs = nonuniform->findChild<NonuniformWindBarbItem *>("nonuniformBarbs");
    if (!wind || !cnr || !barbs || !wind->setData({0, 15, 150, 900}, {1, 2, 3, 4})
        || !cnr->setData({0, 15, 150, 900}, {-10, -9, -8, -7})) return 14;
    if (!barbs->appendColumn(std::make_shared<const NonuniformVerticalWindProfileUnit>(
            NonuniformVerticalWindProfileUnit{std::chrono::system_clock::now(),
                {10, 80, 500}, {{1, 2, 0}, {3, 4, 0}, {5, 6, 0}}}))) return 15;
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
            QVector<double> spectrum(Cdl5ActiveCollector::Points);
            for (int row = 0; row < Cdl5ActiveCollector::Rows; ++row)
                for (int bin = 0; bin < Cdl5ActiveCollector::Columns; ++bin) {
                    const double f = (bin - (42.0 + channel * 15.0)) / 9.0;
                    const double r = (row - 200.0) / 100.0;
                    spectrum[row * Cdl5ActiveCollector::Columns + bin] = 1.0 + (100 + 10 * std::sin(x)) * std::exp(-f*f-r*r);
                }
            Q_EMIT cdl5->spectrumReady(channel, spectrum);
        }
    });
    if (argc > 1) sample.start(100); // 演示数据仅用于截图，不进入生产程序。
    QTimer::singleShot(8000, &app, [&] {
        if (argc > 1 && !window->grabWindow().save(QString::fromLocal8Bit(argv[1]))) { app.exit(7); return; }
        if (laser->isOpen() || cdl5->device().isOpen()) { app.exit(8); return; }
        std::cout << "4 devices, 3 tasks, both DAQ families registered in every task, unique backends, 3 ADC charts, nonuniform chart types and data, 8 second smoke passed\n";
        app.quit();
    });
    return app.exec();
}
