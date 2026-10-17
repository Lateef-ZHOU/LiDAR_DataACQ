#include "RhiSurfaceItem.h"
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickWindow>
#include <QtTest/QTest>
#include <rhi/qrhi.h>
#include <limits>

int runSelfTest(QQuickWindow *window, const QString &outputDirectory)
{
    QDir output(outputDirectory);
    if (!output.mkpath(QStringLiteral(".")) || !window)
        return 2;
    QJsonArray checks;
    int failures = 0;
    const auto check = [&](const char *name, bool success) {
        checks.append(QJsonObject{{"name", QLatin1String(name)}, {"passed", success}});
        qInfo().noquote() << (success ? "PASS" : "FAIL") << name;
        if (!success)
            ++failures;
    };
    auto *controller = window->findChild<SurfaceController *>(QStringLiteral("controller"));
    auto *surface = window->findChild<RhiSurfaceItem *>(QStringLiteral("surface"));
    auto *pages = window->findChild<QQuickItem *>(QStringLiteral("pages"));
    if (!controller || !surface || !pages)
        return 2;
    const auto stats = surface->stats();
    const auto ready = [&] {
        return QTest::qWaitFor([&] {
            return stats->revision.load() == controller->preparedCount() && stats->draws.load() > 0;
        }, 5000);
    };
    const auto grab = [&](const QString &name) {
        QTest::qWait(100);
        const QImage full = window->grabWindow();
        const qreal ratio = full.devicePixelRatio();
        const QPointF pos = surface->mapToScene(QPointF(0, 0));
        const QImage image = full.copy(QRect(qRound(pos.x() * ratio), qRound(pos.y() * ratio),
                                            qRound(surface->width() * ratio), qRound(surface->height() * ratio)));
        check(qPrintable(name + " saved"), !image.isNull() && image.save(output.filePath(name + ".png")));
        return image;
    };
    check("window exposed", QTest::qWaitForWindowExposed(window, 5000));
    check("first surface presented", ready());
    check("Direct3D 11 backend", stats->backend.load() == static_cast<int>(QRhi::D3D11));
    const QImage original = grab(QStringLiteral("01-height"));
    int coloredPixels = 0;
    for (int y = 0; y < original.height(); ++y)
        for (int x = 0; x < original.width(); ++x) {
            const QColor c = original.pixelColor(x, y);
            if (c.green() > 60 || c.red() > 60)
                ++coloredPixels;
        }
    check("height surface occupies real pixels", coloredPixels > 10000);

    const auto rawBefore = controller->raw();
    check("range accepted", controller->setRange(30, 100));
    check("clamped surface presented", ready());
    const auto prepared = controller->prepared();
    const auto tops = std::count(prepared.heights.cbegin(), prepared.heights.cend(), 1.0f);
    const auto bottoms = std::count(prepared.heights.cbegin(), prepared.heights.cend(), 0.0f);
    check("top and bottom contain flat regions", tops > 1000 && bottoms > 1000);
    check("range leaves raw spectrum unchanged", controller->raw() == rawBefore);
    const QImage plateau = grab(QStringLiteral("02-clamped"));
    check("clamping changes image", plateau != original);

    QVector<quint64> edgeValues(SurfaceGrid{}.pointCount(), 30);
    edgeValues[0] = 0;
    edgeValues[1] = 30;
    edgeValues[2] = 65;
    edgeValues[3] = 100;
    edgeValues[4] = std::numeric_limits<quint64>::max();
    controller->submitFrame(edgeValues);
    const auto &edgeHeights = controller->prepared().heights;
    check("integer extremes and midpoint clamp correctly", edgeHeights[0] == 0.0f && edgeHeights[1] == 0.0f
        && edgeHeights[2] == 0.5f && edgeHeights[3] == 1.0f && edgeHeights[4] == 1.0f && controller->raw() == edgeValues);
    const auto validRevision = controller->preparedCount();
    check("invalid range and shape rejected", !controller->setRange(100, 100) && !controller->setRange(-1, 100)
        && !controller->submitFrame({1, 2}) && controller->preparedCount() == validRevision);
    controller->generateFrame();
    check("synthetic surface restored", ready());

    bool upright = true;
    for (int az = -180; az <= 180; az += 15)
        for (int el = -85; el <= 85; el += 5) {
            SurfaceCamera camera;
            camera.yaw = static_cast<float>(az);
            camera.pitch = static_cast<float>(el);
            const QVector3D up = camera.view().mapVector(QVector3D(0, 0, 1));
            upright = upright && std::abs(up.x()) < 0.000001f && up.y() > 0.0f;
        }
    check("875 camera orientations keep Z screen-vertical", upright);
    SurfaceCamera pole;
    pole.rotate(0, 10000);
    pole.scale(10000);
    check("upper pole and zoom bounded", pole.pitch == 85.0f && pole.zoom == 4.0f);
    pole.rotate(0, -10000);
    pole.scale(-10000);
    check("lower pole and zoom bounded", pole.pitch == -85.0f && pole.zoom == 0.4f);

    const auto beforeInput = surface->camera();
    const QPoint center = surface->mapToScene(QPointF(surface->width() / 2, surface->height() / 2)).toPoint();
    const auto uploadsBeforeInput = stats->uploads.load();
    const auto drawsBeforeInput = stats->draws.load();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, center);
    QTest::mouseMove(window, center + QPoint(100, 25), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, center + QPoint(100, 25));
    QWheelEvent wheel(QPointF(center), QPointF(window->mapToGlobal(center)), QPoint(), QPoint(0, 240),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    check("mouse drag and wheel reach item", surface->camera().yaw != beforeInput.yaw
        && surface->camera().pitch != beforeInput.pitch && surface->camera().zoom > beforeInput.zoom);
    check("input requests a draw", QTest::qWaitFor([&] { return stats->draws.load() > drawsBeforeInput; }, 5000));
    const QImage rotated = grab(QStringLiteral("03-rotated-zoomed"));
    check("rotation and zoom change image", rotated != plateau);
    check("camera does not upload spectrum again", stats->uploads.load() == uploadsBeforeInput);
    const SurfaceCamera savedCamera = surface->camera();

    pages->setProperty("currentIndex", 1);
    QTest::qWait(150);
    check("StackLayout hides item and closes controller gate", !surface->isVisible() && !controller->active());
    const auto hiddenPrepared = controller->preparedCount(), hiddenUploads = stats->uploads.load();
    const auto hiddenDraws = stats->draws.load();
    for (int frame = 0; frame < 12; ++frame)
        controller->generateFrame();
    controller->setRange(20, 80);
    QTest::qWait(200);
    check("hidden input prepares and uploads no frames", controller->preparedCount() == hiddenPrepared
        && stats->uploads.load() == hiddenUploads && stats->draws.load() == hiddenDraws);
    pages->setProperty("currentIndex", 0);
    check("show presents latest received frame", ready() && stats->sourceFrame.load() == controller->receivedCount());
    check("show prepares only one latest snapshot", controller->preparedCount() == hiddenPrepared + 1);
    check("show preserves view", surface->camera().view() == savedCamera.view() && surface->camera().zoom == savedCamera.zoom);
    const QImage restored = grab(QStringLiteral("04-restored-latest"));
    check("hidden input changes resumed image", restored != rotated);
    surface->update();
    check("resumed image already equals explicit repaint", grab(QStringLiteral("05-explicit-repaint")) == restored);

    window->setPersistentGraphics(false);
    window->setPersistentSceneGraph(false);
    const auto createdBeforeRelease = stats->created.load(), destroyedBeforeRelease = stats->destroyed.load();
    window->hide();
    window->releaseResources();
    check("hidden window destroys renderer", QTest::qWaitFor([&] { return stats->destroyed.load() > destroyedBeforeRelease; }, 5000));
    check("window hide closes controller gate", !controller->active());
    const auto releasedPrepared = controller->preparedCount();
    for (int frame = 0; frame < 5; ++frame)
        controller->generateFrame();
    check("released window retains latest raw only", controller->preparedCount() == releasedPrepared);
    window->show();
    check("window re-exposed", QTest::qWaitForWindowExposed(window, 5000));
    check("new renderer uploads current snapshot", ready() && stats->created.load() > createdBeforeRelease
        && stats->sourceFrame.load() == controller->receivedCount());
    check("renderer recreation preserves camera", surface->camera().view() == savedCamera.view() && surface->camera().zoom == savedCamera.zoom);
    const QImage rebuilt = grab(QStringLiteral("06-resource-rebuilt"));
    surface->update();
    check("rebuilt image equals explicit repaint", grab(QStringLiteral("07-rebuilt-repaint")) == rebuilt);

    window->resize(940, 640);
    QTest::qWait(150);
    const QImage resized = grab(QStringLiteral("08-resized"));
    check("resizing rebuilds target at new size", resized.size() != rebuilt.size() && stats->sourceFrame.load() == controller->receivedCount());
    const auto idleDraws = stats->draws.load();
    QTest::qWait(250);
    check("idle renderer does not spin", stats->draws.load() == idleDraws);
    window->showMinimized();
    check("minimizing closes controller gate", QTest::qWaitFor([&] { return !controller->active(); }, 5000));
    const auto minimizedPrepared = controller->preparedCount();
    for (int frame = 0; frame < 5; ++frame)
        controller->generateFrame();
    check("minimized input prepares no frames", controller->preparedCount() == minimizedPrepared);
    window->showNormal();
    check("restoring minimized window presents latest", QTest::qWaitForWindowExposed(window, 5000)
        && ready() && stats->sourceFrame.load() == controller->receivedCount());
    check("minimizing preserves view", surface->camera().view() == savedCamera.view() && surface->camera().zoom == savedCamera.zoom);
    const auto streamStart = controller->receivedCount(), uploadsAtStreamStart = stats->uploads.load();
    window->setProperty("streaming", true);
    QTest::qWait(1100);
    window->setProperty("streaming", false);
    check("10 Hz live input reaches rendering", ready() && controller->receivedCount() >= streamStart + 8
        && stats->uploads.load() >= uploadsAtStreamStart + 8 && stats->sourceFrame.load() == controller->receivedCount());
    pages->setProperty("currentIndex", 1);
    QTest::qWait(100);
    const auto streamHiddenStart = controller->receivedCount(), streamHiddenPrepared = controller->preparedCount();
    window->setProperty("streaming", true);
    QTest::qWait(1100);
    window->setProperty("streaming", false);
    check("10 Hz hidden input retains raw without preparing", controller->receivedCount() >= streamHiddenStart + 8
        && controller->preparedCount() == streamHiddenPrepared);
    pages->setProperty("currentIndex", 0);
    check("streaming hide/show resumes latest only", ready() && controller->preparedCount() == streamHiddenPrepared + 1
        && stats->sourceFrame.load() == controller->receivedCount());
    window->resize(1120, 760);
    surface->resetCamera();
    controller->setRange(30, 100);
    QTest::qWait(150);
    check("overview saved", window->grabWindow().save(output.filePath(QStringLiteral("overview.png"))));

    QJsonObject result{{"qt", QT_VERSION_STR}, {"backend", "Direct3D11"}, {"rows", SurfaceGrid{}.rows},
        {"columns", SurfaceGrid{}.columns}, {"checks", checks}, {"failures", failures},
        {"rendererCreations", static_cast<qint64>(stats->created.load())},
        {"topClampedVertices", static_cast<qint64>(tops)}, {"bottomClampedVertices", static_cast<qint64>(bottoms)}};
    QFile json(output.filePath(QStringLiteral("results.json")));
    if (!json.open(QIODevice::WriteOnly))
        return 2;
    json.write(QJsonDocument(result).toJson());
    return failures == 0 ? 0 : 1;
}
