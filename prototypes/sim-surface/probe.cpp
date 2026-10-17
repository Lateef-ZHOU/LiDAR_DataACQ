// 用真实虚拟官邸和真实页面验证双路收谱；压力段复用本次采集的谱，不计入真实设备帧率。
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
    QQuickVTKItem::setGraphicsApi();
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
    auto *beta = qobject_cast<SurfaceChart *>(card.surfaceChart());
    auto *surface = qobject_cast<SurfaceItem *>(beta->item());
    auto *vtkChart = qobject_cast<Spec3DChart *>(card.spec3DChart());
    auto *vtkItem = qobject_cast<Spec3DItem *>(vtkChart->item());
    const auto stats = surface->stats();
    const auto ready = [&] {
        return QTest::qWaitFor([&] { return stats->draws > 0 && stats->revision == beta->preparedCount(); }, 5000);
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
    check("virtual card offers five chart tabs", bar && bar->property("count").toInt() == 5);
    if (!bar) return 2;
    bar->setProperty("currentIndex", 0);
    check("Beta tab prepares and renders initial surface", ready());
    check("embedded surface follows OpenGL backend", stats->backend == static_cast<int>(QRhi::OpenGLES2));
    card.setSave(false);
    card.setAccum(1);
    gimbal.onConnect();
    QTest::qWait(300);
    card.onConnect();
    QTest::qWait(300);
    card.onTestStart();
    check("live virtual card delivers three spectra", QTest::qWaitFor([&] { return beta->receivedCount() >= 3; }, 8000));
    check("live spectrum presented", ready());
    check("clamp range accepted", beta->setRange(30, 1000));
    check("live clamped spectrum presented", ready());
    const auto countTop = [&] { return std::count(surface->surface().heights.begin(), surface->surface().heights.end(), 1.0f); };
    check("live range produces plateau vertices", countTop() > 100);
    check("real Beta tab screenshot", window->grabWindow().save(output.filePath("01-beta-live.png")));

    bar->setProperty("currentIndex", 1);
    QTest::qWait(150);
    const quint64 hiddenPrepared = beta->preparedCount(), hiddenUploaded = stats->uploads;
    const quint64 beforeHidden = beta->receivedCount();
    check("hidden Beta still receives two live frames", QTest::qWaitFor([&] { return beta->receivedCount() >= beforeHidden + 2; }, 5000));
    check("hidden Beta does not prepare or upload", beta->preparedCount() == hiddenPrepared && stats->uploads == hiddenUploaded);
    card.onTestStop();
    QTest::qWait(400);
    check("VTK tab screenshot", window->grabWindow().save(output.filePath("02-vtk-live.png")));
    // 在 VTK 所属渲染线程读取其真正收到的谱，然后在 GUI 线程验两路一致。
    struct Capture { QVector<double> values; bool done = false; };
    auto capture = std::make_shared<Capture>();
    vtkItem->dispatch_async([capture, &app](vtkRenderWindow *, QQuickVTKItem::vtkUserData data) {
        QVector<double> values;
        if (auto *pipeline = Spec3DPipeline::SafeDownCast(data)) {
            auto *array = vtkDoubleArray::SafeDownCast(pipeline->image->GetPointData()->GetScalars());
            if (array) {
                values.resize(array->GetNumberOfValues());
                std::copy_n(array->GetPointer(0), values.size(), values.begin());
            }
        }
        QMetaObject::invokeMethod(&app, [capture, values = std::move(values)]() mutable {
            capture->values = std::move(values);
            capture->done = true;
        }, Qt::QueuedConnection);
    });
    vtkItem->scheduleRender();
    check("capture actual VTK spectrum", QTest::qWaitFor([&] { return capture->done; }, 5000) && capture->values.size() == 90000);
    bar->setProperty("currentIndex", 0);
    check("tab return presents latest live frame once", ready() && beta->preparedCount() == hiddenPrepared + 1
          && stats->sourceFrame == beta->receivedCount());
    bool exact = capture->values.size() == surface->surface().heights.size();
    for (qsizetype i = 0; exact && i < capture->values.size(); ++i)
        exact = surface->surface().heights[i] == static_cast<float>((std::clamp(capture->values[i], 30.0, 1000.0) - 30.0) / 970.0);
    check("both receivers use same acquired frame and Beta clamps every value", exact);
    check("Beta clamp leaves VTK raw peak above cap", !capture->values.isEmpty()
          && *std::max_element(capture->values.begin(), capture->values.end()) > 1000);

    // 页面交还 Item 后，在同一 OpenGL 窗口同时绘制，核对 VTK 外部命令与 QRhi 的状态互不污染。
    const auto detach = [&] { for (auto *item : card.chartItems()) { item->setParentItem(nullptr); item->setParent(nullptr); } };
    window->hide();
    detach();
    delete window;
    QQuickWindow comparison;
    comparison.resize(1200, 650);
    comparison.setTitle(QStringLiteral("VTK / Surface Beta 同窗验证"));
    vtkItem->setParentItem(comparison.contentItem());
    vtkItem->setSize(QSizeF(600, 650));
    vtkItem->setVisible(true);
    surface->setParentItem(comparison.contentItem());
    surface->setPosition(QPointF(600, 0));
    surface->setSize(QSizeF(600, 650));
    surface->setVisible(true);
    vtkChart->setVisibleToUser(true);
    vtkChart->setValLo(30);
    vtkChart->setValHi(1000);
    // 下半段为手工组装的比较窗口，数据 / 范围通知直接触发 present，窗口始终可见。
    QObject::connect(beta, &SurfaceChart::dataChanged, beta, &SurfaceChart::present);
    QObject::connect(beta, &SurfaceChart::rangeChanged, beta, &SurfaceChart::present);
    beta->present();
    comparison.show();
    check("same window VTK and Beta exposed", QTest::qWaitForWindowExposed(&comparison) && ready());
    QTest::qWait(300);
    const QImage both = comparison.grabWindow();
    check("same window comparison screenshot", !both.isNull() && both.save(output.filePath("03-both-clamped.png")));
    const auto colored = [&](int first, int last) {
        int count = 0;
        for (int y = 0; y < both.height(); ++y)
            for (int x = first; x < last; ++x) {
                const QColor c = both.pixelColor(x, y);
                if (c.saturation() > 70 && c.value() > 50) ++count;
            }
        return count;
    };
    check("both surfaces contain colored pixels", !both.isNull() && colored(0, both.width()/2) > 1000
          && colored(both.width()/2, both.width()) > 1000);

    vtkChart->setValLo(0.25);
    vtkChart->setValHi(0.5);
    struct AxisRange { double low = 0, high = 0; bool done = false; };
    auto fractionalRange = std::make_shared<AxisRange>();
    vtkItem->dispatch_async([fractionalRange, &app](vtkRenderWindow *, QQuickVTKItem::vtkUserData data) {
        if (auto *pipeline = Spec3DPipeline::SafeDownCast(data)) {
            const auto *range = pipeline->axes->GetZAxisRange();
            QMetaObject::invokeMethod(&app, [fractionalRange, low = range[0], high = range[1]] {
                *fractionalRange = {low, high, true};
            }, Qt::QueuedConnection);
        }
    });
    vtkItem->scheduleRender();
    check("VTK comparison preserves sub-unit double Z range", QTest::qWaitFor([&] { return fractionalRange->done; }, 5000)
          && fractionalRange->low == 0.25 && fractionalRange->high == 0.5);
    vtkChart->setValHi(1000);
    vtkChart->setValLo(30);

    // 连续更新成本：采集已停止，重复本次实收谱；VTK 隐藏，模拟通常的 Beta 单页使用。
    vtkItem->setVisible(false);
    vtkChart->setVisibleToUser(false);
    surface->setPosition(QPointF(0, 0));
    surface->setSize(QSizeF(1200, 650));
    auto replay = capture->values;
    QJsonArray measurements;
    for (int interval : {100, 16}) {
        QVector<double> prepareMs;
        const quint64 startUploads = stats->uploads, startBytes = stats->uploadedBytes;
        stats->beginMeasurement();
        int sent = 0;
        QTimer timer;
        timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer, &QTimer::timeout, &app, [&] {
            beta->updateSpectrum(replay);
            prepareMs.append(beta->lastPrepareNs() / 1.0e6);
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
    check("invalid range rejected", !beta->setRange(-1, 10) && !beta->setRange(10, 1));
    check("auto range restored", beta->setRange(0, 0) && ready());
    const auto &autoHeights = surface->surface().heights;
    check("auto range spans zero to one", !autoHeights.isEmpty() && *std::min_element(autoHeights.begin(), autoHeights.end()) == 0
          && *std::max_element(autoHeights.begin(), autoHeights.end()) == 1);
    beta->updateSpectrum({});
    check("empty frame zero fills all points", ready() && std::all_of(surface->surface().heights.cbegin(),
          surface->surface().heights.cend(), [](float h) { return h == 0.0f; }));
    replay.fill(42);
    beta->updateSpectrum(replay);
    check("constant auto range produces finite flat top", std::all_of(surface->surface().heights.begin(),
          surface->surface().heights.end(), [](float h) { return h == 1.0f; }));
    replay[0] = 0;
    replay[1] = 500;
    replay[2] = std::numeric_limits<double>::max();
    beta->setRange(0, 1000);
    beta->updateSpectrum(replay);
    const auto &edges = surface->surface().heights;
    check("double extreme clamps before float conversion without changing raw", edges[0] == 0.0f
          && edges[1] == 0.5f && edges[2] == 1.0f && replay[2] == std::numeric_limits<double>::max());
    // 不连接真设备：逐一实例化实际型号页面，验证属性接线、尺寸与 Item 的摘还寿命。
    comparison.hide();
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
        checkPage(dual, {"homSurface", "cdlSurface"}, {0, 2});
    }
    QJsonObject result{{"failures", failures}, {"checks", checks}, {"measurements", measurements},
        {"grid", "450x200"}, {"backend", "OpenGL (VTK main-window requirement)"},
        {"live_received", static_cast<qint64>(beforeHidden + 2)},
        {"raw_min", capture->values.isEmpty() ? 0 : static_cast<qint64>(*std::min_element(capture->values.begin(), capture->values.end()))},
        {"raw_max", capture->values.isEmpty() ? 0 : static_cast<qint64>(*std::max_element(capture->values.begin(), capture->values.end()))}};
    QFile report(output.filePath("results.json"));
    if (!report.open(QIODevice::WriteOnly) || report.write(QJsonDocument(result).toJson()) < 0) ++failures;
    vtkChart->setVisibleToUser(false);
    detach();
    comparison.hide();
    return failures ? 1 : 0;
}
