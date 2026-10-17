// 用真实虚拟官邸和真实页面验证采集、Direct3D 绘图及隐藏恢复；压力段复用本次采集的谱，不计入真实设备帧率。
#include "Device/DAQ/Sim/SimCardDevice.h"
#include "Device/GMB/Sim/SimGimbalDevice.h"
#include "Device/DAQ/Hfnl/HfnlDevice.h"
#include "Device/DAQ/LidarQ/LidarQDevice.h"
#include "data_checks.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTimer>
#include <QtTest/QTest>
#include <limits>

namespace {
QJsonObject distribution(QVector<double> values)
{
    if (values.isEmpty()) return {{"samples", 0}};
    std::sort(values.begin(), values.end());
    const auto percentile = [&](double p) { return values[static_cast<qsizetype>(p * (values.size() - 1))]; };
    return {{"samples", values.size()}, {"p50_ms", percentile(0.5)}, {"p95_ms", percentile(0.95)}, {"max_ms", values.back()}};
}
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "windows");
    qputenv("QSG_RHI_PROFILE", "1");
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);
    QGuiApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    if (argc != 2) return 2;
    QDir output(QString::fromLocal8Bit(argv[1]));
    if (!output.mkpath(".")) return 2;
    QJsonArray checks;
    int failures = 0;
    const auto check = [&](const char *name, bool ok) {
        checks.append(QJsonObject{{"name", QLatin1String(name)}, {"passed", ok}});
        qInfo() << (ok ? "PASS" : "FAIL") << name;
        if (!ok) ++failures;
    };
    checkSpectrumData(output, check);
    SimGimbalDevice gimbal;
    SimCardDevice card({gimbal});
    auto *controller = qobject_cast<SurfaceChart *>(card.surfaceChart());
    auto *surface = qobject_cast<SurfaceItem *>(controller->item());
    const auto stats = surface->stats();
    const auto ready = [&] {
        return QTest::qWaitFor([&] { return stats->draws > 0 && stats->revision == controller->preparedCount(); }, 5000);
    };
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"device", QVariant::fromValue(&card)}});
    engine.loadFromModule("Lidar", "Probe");
    if (engine.rootObjects().isEmpty()) return 2;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    // Windows 启动器的 SW_HIDE 会覆盖首次 ShowWindow；测试自己显式重新展示场景。
    window->hide();
    window->show();
    check("real device chart page exposed", QTest::qWaitForWindowExposed(window));
    auto *charts = window->findChild<QObject *>("charts");
    QObject *bar = nullptr;
    for (auto *object : charts->findChildren<QObject *>())
        if (object->inherits("QQuickTabBar")) { bar = object; break; }
    check("virtual card offers four chart tabs", bar && bar->property("count").toInt() == 4);
    if (!bar) return 2;
    bar->setProperty("currentIndex", 0);
    check("Surface tab prepares and renders initial surface", ready());
    check("embedded surface uses Direct3D11", stats->backend == static_cast<int>(QRhi::D3D11));
    card.setSave(false);
    card.setAccum(1);
    gimbal.onConnect();
    QTest::qWait(300);
    card.onConnect();
    QTest::qWait(300);
    card.onTestStart();
    check("live virtual card delivers three spectra", QTest::qWaitFor([&] { return controller->receivedCount() >= 3; }, 8000));
    check("live spectrum presented", ready());
    check("clamp range accepted", controller->setRange(30, 1000));
    check("live clamped spectrum presented", ready());
    const auto countTop = [&] { return std::count(surface->surface().heights.begin(), surface->surface().heights.end(), 1.0f); };
    check("live range produces plateau vertices", countTop() > 100);
    check("real Surface tab screenshot", window->grabWindow().save(output.filePath("01-surface-live.png")));

    bar->setProperty("currentIndex", 1);
    QTest::qWait(150);
    const quint64 hiddenPrepared = controller->preparedCount(), hiddenUploaded = stats->uploads;
    const quint64 beforeHidden = controller->receivedCount();
    check("hidden Surface still receives two live frames", QTest::qWaitFor([&] { return controller->receivedCount() >= beforeHidden + 2; }, 5000));
    check("hidden Surface does not prepare or upload", controller->preparedCount() == hiddenPrepared && stats->uploads == hiddenUploaded);
    card.onTestStop();
    QTest::qWait(400);
    check("2D wind tab screenshot", window->grabWindow().save(output.filePath("02-wind-live.png")));
    const QVector<double> acquired = controller->raw();
    bar->setProperty("currentIndex", 0);
    check("tab return presents latest live frame once", ready() && controller->preparedCount() == hiddenPrepared + 1
          && stats->sourceFrame == controller->receivedCount());
    bool exact = acquired.size() == surface->surface().heights.size();
    for (qsizetype i = 0; exact && i < acquired.size(); ++i)
        exact = surface->surface().heights[i] == static_cast<float>((std::clamp(acquired[i], 30.0, 1000.0) - 30.0) / 970.0);
    check("rendered heights match every acquired double after clamp", exact);
    check("display clamp leaves raw peak above cap", !acquired.isEmpty()
          && *std::max_element(acquired.begin(), acquired.end()) > 1000);
    QTest::qWait(150);
    const QImage picture = window->grabWindow();
    int colored = 0;
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x) {
            const QColor c = picture.pixelColor(x, y);
            if (c.saturation() > 70 && c.value() > 50) ++colored;
        }
    check("Direct3D surface contains colored pixels", !picture.isNull() && colored > 1000);

    // 保留真实 QML 门控，分别验证窗口隐藏和最小化；隐藏期间到料只覆盖控制层原谱。
    for (bool minimize : {false, true}) {
        if (minimize) window->showMinimized(); else window->hide();
        QTest::qWait(200);
        const auto prepared = controller->preparedCount();
        const quint64 uploaded = stats->uploads;
        controller->updateSpectrum(acquired);
        controller->updateSpectrum(acquired);
        QTest::qWait(100);
        check(minimize ? "minimized window does not prepare or upload" : "hidden window does not prepare or upload",
              controller->preparedCount() == prepared && stats->uploads == uploaded);
        window->showNormal();
        check("window restore presents newest frame once", QTest::qWaitForWindowExposed(window) && ready()
              && controller->preparedCount() == prepared + 1 && stats->sourceFrame == controller->receivedCount());
    }

    // 连续更新复用本次实收谱，完整经过生产页面和可见性门控。
    auto replay = acquired;
    QJsonArray measurements;
    for (int interval : {100, 16}) {
        QVector<double> prepareMs;
        const quint64 startUploads = stats->uploads, startBytes = stats->uploadedBytes;
        stats->beginMeasurement();
        int sent = 0;
        QTimer timer;
        timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer, &QTimer::timeout, &app, [&] {
            controller->updateSpectrum(replay);
            prepareMs.append(controller->lastPrepareNs() / 1.0e6);
            if (++sent == 120) timer.stop();
        });
        QElapsedTimer elapsed;
        elapsed.start();
        timer.start(interval);
        const bool completed = QTest::qWaitFor([&] { return sent >= 120; }, interval * 120 + 5000);
        const qint64 duration = elapsed.elapsed();
        timer.stop();
        check("continuous replay completed and newest frame presented", completed && ready());
        const auto samples = stats->endMeasurement();
        QVector<double> sync, enqueue, record, gpu;
        for (const auto &sample : samples) {
            sync.append(sample.syncNs / 1.0e6);
            record.append(sample.recordNs / 1.0e6);
            if (sample.uploadEnqueueNs > 0) enqueue.append(sample.uploadEnqueueNs / 1.0e6);
            if (sample.delayedWindowGpuMs > 0) gpu.append(sample.delayedWindowGpuMs);
        }
        measurements.append(QJsonObject{{"requested_interval_ms", interval}, {"sent", sent}, {"elapsed_ms", duration},
            {"uploads", static_cast<qint64>(stats->uploads - startUploads)}, {"height_bytes", static_cast<qint64>(stats->uploadedBytes - startBytes)},
            {"prepare", distribution(prepareMs)}, {"sync", distribution(sync)}, {"upload_cpu_enqueue", distribution(enqueue)},
            {"render_cpu_record", distribution(record)}, {"delayed_entire_window_gpu", distribution(gpu)}});
    }
    const quint64 stableDraws = stats->draws;
    QTest::qWait(250);
    check("idle surface does not continuously render", stats->draws == stableDraws);
    check("invalid range rejected", !controller->setRange(-1, 10) && !controller->setRange(10, 1));
    check("auto range restored", controller->setRange(0, 0) && ready());
    const auto &autoHeights = surface->surface().heights;
    check("auto range spans zero to one", !autoHeights.isEmpty() && *std::min_element(autoHeights.begin(), autoHeights.end()) == 0
          && *std::max_element(autoHeights.begin(), autoHeights.end()) == 1);
    controller->updateSpectrum({});
    check("empty frame zero fills all points", ready() && std::all_of(surface->surface().heights.cbegin(),
          surface->surface().heights.cend(), [](float h) { return h == 0.0f; }));
    replay.fill(42);
    controller->updateSpectrum(replay);
    check("constant auto range produces finite flat top", std::all_of(surface->surface().heights.begin(),
          surface->surface().heights.end(), [](float h) { return h == 1.0f; }));
    replay[0] = 0;
    replay[1] = 500;
    replay[2] = std::numeric_limits<double>::max();
    controller->setRange(0, 1000);
    controller->updateSpectrum(replay);
    const auto &edges = surface->surface().heights;
    check("double extreme clamps before float conversion without changing raw", edges[0] == 0.0f
          && edges[1] == 0.5f && edges[2] == 1.0f && replay[2] == std::numeric_limits<double>::max());
    // 不连接真设备：逐一实例化实际型号页面，验证属性接线、尺寸与 Item 的摘还寿命。
    window->hide();
    const auto checkPage = [&](DeviceBase &device, const QStringList &properties, const QList<int> &tabs) {
        QQuickWindow hardwareWindow;
        hardwareWindow.resize(1100, 760);
        QQmlComponent component(&engine, device.chartsQml());
        QObject *object = component.createWithInitialProperties({{"device", QVariant::fromValue(&device)}});
        auto *page = qobject_cast<QQuickItem *>(object);
        check("hardware chart QML instantiates without device connection", page != nullptr);
        if (!page) { qWarning() << component.errors(); delete object; return; }
        page->setParentItem(hardwareWindow.contentItem());
        page->setSize(hardwareWindow.size());
        QObject *tabBar = nullptr;
        for (auto *child : page->findChildren<QObject *>())
            if (child->inherits("QQuickTabBar")) { tabBar = child; break; }
        hardwareWindow.show();
        check("hardware chart window exposed", QTest::qWaitForWindowExposed(&hardwareWindow));
        for (qsizetype i = 0; i < properties.size(); ++i) {
            auto *chart = qobject_cast<SurfaceChart *>(device.property(qPrintable(properties[i])).value<QObject *>());
            check("hardware page exposes new Surface controller", chart && tabBar);
            if (!chart || !tabBar) continue;
            auto *panel = qobject_cast<SurfaceItem *>(chart->item());
            const SurfaceGrid shape{chart->rows(), chart->columns()};
            QVector<double> raw(shape.pointCount(), 0.25);
            raw[shape.pointCount() / 2] = chart->valMax();
            chart->updateSpectrum(raw);
            tabBar->setProperty("currentIndex", tabs[i]);
            const auto status = panel->stats();
            check(qPrintable(QString("hardware page %1 %2x%3 renders actual max range").arg(properties[i]).arg(shape.rows).arg(shape.columns)),
                QTest::qWaitFor([&] { return status->draws > 0 && status->sourceFrame == chart->receivedCount(); }, 5000)
                && panel->surface().zMax == chart->valMax() && panel->axisFrame().scales.size() == 3);
        }
        for (auto *item : device.chartItems()) { item->setParentItem(nullptr); item->setParent(nullptr); }
        delete page;
        hardwareWindow.hide();
    };
    {
        LidarQDevice first(LidarQGeometry::Geo450x200), second(LidarQGeometry::Geo640x128);
        HfnlDevice dual;
        checkPage(first, {"surface"}, {0});
        checkPage(second, {"surface"}, {0});
        checkPage(dual, {"homSurface", "cdlSurface"}, {0, 1});
    }
    QJsonObject result{{"failures", failures}, {"checks", checks}, {"measurements", measurements},
        {"grid", "450x200"}, {"backend", "Direct3D11"},
        {"live_received", static_cast<qint64>(beforeHidden + 2)},
        {"raw_min", acquired.isEmpty() ? 0 : static_cast<qint64>(*std::min_element(acquired.begin(), acquired.end()))},
        {"raw_max", acquired.isEmpty() ? 0 : static_cast<qint64>(*std::max_element(acquired.begin(), acquired.end()))}};
    QFile report(output.filePath("results.json"));
    if (!report.open(QIODevice::WriteOnly) || report.write(QJsonDocument(result).toJson()) < 0) ++failures;
    for (auto *item : card.chartItems()) { item->setParentItem(nullptr); item->setParent(nullptr); }
    delete window;
    return failures ? 1 : 0;
}
