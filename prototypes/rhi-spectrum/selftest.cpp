#include "../surface_test_access.h"
#include "DemoSource.h"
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
    SurfaceTestAccess access(window->property("control").value<QObject *>());
    auto *controller = &access;
    auto *surface = controller ? qobject_cast<SurfaceItem *>(controller->item()) : nullptr;
    auto *viewport = window->findChild<QQuickItem *>(QStringLiteral("viewport"));
    auto *demo = window->property("demo").value<DemoSource *>();
    auto *pages = window->findChild<QQuickItem *>(QStringLiteral("pages"));
    if (!controller || !surface || !pages || !viewport || !demo)
        return 2;
    const SurfaceGrid grid{controller->rows(), controller->columns()};
    const auto meshStep = surfaceMeshStep(grid, kSurfaceSize);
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
    const auto supersampled = [&] {
        const qreal dpr = window->effectiveDevicePixelRatio();
        const QSize expected(2 * qRound(surface->width() * dpr), 2 * qRound(surface->height() * dpr));
        return surface->sampleCount() == 1 && surface->smooth() && surface->effectiveColorBufferSize() == expected;
    };
    check("surface uses twice the physical width and height with linear downsampling", supersampled());
    const auto &initialAxes = surface->axisFrame();
    check("three axes carry actual index bounds and power range", initialAxes.scales.size() == 3
        && initialAxes.scales[0].low == 0 && initialAxes.scales[0].high == grid.columns - 1
        && initialAxes.scales[1].low == 0 && initialAxes.scales[1].high == grid.rows - 1
        && initialAxes.scales[2].low == 0 && initialAxes.scales[2].high == 220);
    check("all axis titles visible in default view", std::count_if(initialAxes.labels.begin(), initialAxes.labels.end(),
        [](const auto &label) { return label.object.title; }) == 3);
    check("ticks include exact lower and upper limits", SurfaceAxes::ticks(30, 100, 4).first() == 30
        && SurfaceAxes::ticks(30, 100, 4).last() == 100 && SurfaceAxes::ticks(0, 199, 4).last() == 199);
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
    check("demonstration retains fractional heights", std::count_if(rawBefore.cbegin(), rawBefore.cend(),
        [](double value) { return value != std::trunc(value); }) > grid.pointCount() / 2);
    check("range accepted", controller->setRange(30, 100));
    check("clamped surface presented", ready());
    check("Z ticks use clamp values rather than normalized height", surface->axisFrame().scales[2].low == 30
        && surface->axisFrame().scales[2].high == 100 && surface->surface().zMin == 30 && surface->surface().zMax == 100);
    // 交界处的端点允许统一避让，不再要求 Z 覆盖其他轴；生成阶段仍须保留所有准确端点。
    QFont rangeFont = QGuiApplication::font();
    rangeFont.setPixelSize(13);
    const auto rangeScene = SurfaceAxes::makeScene(SurfaceAxes::Projection(surface->camera(), surface->size()), grid, 30, 100, rangeFont);
    bool exactEndpoints = true;
    for (int axis = 0; axis < 3; ++axis)
        for (const double value : {rangeScene.scales[axis].low, rangeScene.scales[axis].high})
            exactEndpoints &= std::any_of(rangeScene.labels.begin(), rangeScene.labels.end(),
                [&](const auto &label) { return label.axis == axis && !label.title && label.text == QString::number(value, 'f', 0); });
    check("all axes generate exact endpoint labels before common collision filtering", exactEndpoints);
    const auto prepared = surface->surface();
    const auto tops = std::count(prepared.heights.cbegin(), prepared.heights.cend(), 1.0f);
    const auto bottoms = std::count(prepared.heights.cbegin(), prepared.heights.cend(), 0.0f);
    check("top and bottom contain flat regions", tops > grid.pointCount() / 100 && bottoms > grid.pointCount() / 100);
    check("range leaves raw spectrum unchanged", controller->raw() == rawBefore);
    const QImage plateau = grab(QStringLiteral("02-clamped"));
    check("clamping changes image", plateau != original);

    QVector<double> edgeValues(grid.pointCount(), 30);
    edgeValues[0] = std::numeric_limits<double>::lowest();
    edgeValues[1] = 30;
    edgeValues[2] = 65;
    edgeValues[3] = 100;
    edgeValues[4] = std::numeric_limits<double>::max();
    edgeValues[5] = 30.25;
    edgeValues[6] = 30.5;
    controller->updateSpectrum(edgeValues);
    const auto &edgeHeights = surface->surface().heights;
    check("finite double extremes and midpoint clamp correctly", edgeHeights[0] == 0.0f && edgeHeights[1] == 0.0f
        && edgeHeights[2] == 0.5f && edgeHeights[3] == 1.0f && edgeHeights[4] == 1.0f && controller->raw() == edgeValues);
    check("sub-unit differences survive normalization and GPU float conversion", edgeHeights[5] > 0.0f
        && edgeHeights[6] > edgeHeights[5] && std::abs(edgeHeights[5] * 70.0 - 0.25) < 0.000001
        && std::abs(edgeHeights[6] * 70.0 - 0.5) < 0.000001);
    const auto finiteRevision = controller->preparedCount(), finiteReceived = controller->receivedCount();
    bool nonfiniteRejected = true;
    for (const double invalid : {std::numeric_limits<double>::quiet_NaN(),
                                std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()}) {
        auto invalidFrame = edgeValues;
        invalidFrame[grid.pointCount() / 2] = invalid;
        nonfiniteRejected = !surface->setData(invalidFrame, 30, 100, controller->receivedCount()) && nonfiniteRejected;
    }
    check("nonfinite frames leave raw values and revisions intact", nonfiniteRejected
        && controller->raw() == edgeValues && controller->preparedCount() == finiteRevision
        && controller->receivedCount() == finiteReceived);
    check("flat reference frame presented", ready());
    const QImage flat = grab(QStringLiteral("02b-projection-reference"));
    bool aligned = !flat.isNull();
    // 在网格单元内部取点，坐标对齐检查不采抗锯齿线边缘。
    for (const float x : {(1.5f * meshStep.x() / (grid.columns - 1) - 0.5f) * kSurfaceSize.x(),
                          (8.5f * meshStep.x() / (grid.columns - 1) - 0.5f) * kSurfaceSize.x()})
        for (const float y : {(1.5f * meshStep.y() / (grid.rows - 1) - 0.5f) * kSurfaceSize.y(),
                              (7.5f * meshStep.y() / (grid.rows - 1) - 0.5f) * kSurfaceSize.y()}) {
            const QPointF projected = SurfaceAxes::project(surface->camera(), surface->size(), {x, y, 0});
            const QPoint pixel = (projected * flat.devicePixelRatio()).toPoint();
            if (!flat.rect().contains(pixel)) { aligned = false; continue; }
            const QColor color = flat.pixelColor(pixel);
            aligned = aligned && std::abs(color.red() - 61) <= 3 && std::abs(color.green() - 46) <= 3 && std::abs(color.blue() - 133) <= 3;
        }
    check("axis world projection aligns with four actual surface pixels", aligned);
    const auto colorDifference = [](const QColor &a, const QColor &b) {
        return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue());
    };
    const auto meshVisible = [&](const QImage &image, float z, const QColor &fill, const QColor &ink) {
        // 分别取两组线中点，检查网线落在指定下标，且相邻单元仍保留原色。
        bool visible = !image.isNull();
        const float sx = meshStep.x(), sy = meshStep.y();
        const std::array<QPointF, 6> bins{{{2 * sx, 1.5 * sy}, {5 * sx, 3.5 * sy}, {8 * sx, 6.5 * sy},
                                          {1.5 * sx, 2 * sy}, {4.5 * sx, 4 * sy}, {7.5 * sx, 7 * sy}}};
        for (qsizetype i = 0; i < static_cast<qsizetype>(bins.size()); ++i) {
            const QPointF bin = bins[i];
            const auto pixelAt = [&](const QPointF &point) {
                const QVector3D world(static_cast<float>(point.x() / (grid.columns - 1) - 0.5) * kSurfaceSize.x(),
                                      static_cast<float>(point.y() / (grid.rows - 1) - 0.5) * kSurfaceSize.y(), z);
                return (SurfaceAxes::project(surface->camera(), surface->size(), world) * image.devicePixelRatio()).toPoint();
            };
            const QPoint line = pixelAt(bin);
            bool linePixel = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const QPoint pixel = line + QPoint(dx, dy);
                    linePixel |= image.rect().contains(pixel)
                        && colorDifference(image.pixelColor(pixel), ink) < colorDifference(fill, ink) * 0.35;
                }
            const QPoint cell = pixelAt(bin + (i < 3 ? QPointF(sx / 2, 0) : QPointF(0, sy / 2)));
            if (!image.rect().contains(cell)) { visible = false; continue; }
            const QColor color = image.pixelColor(cell);
            visible = visible && linePixel && std::abs(color.red() - fill.red()) <= 3
                && std::abs(color.green() - fill.green()) <= 3 && std::abs(color.blue() - fill.blue()) <= 3;
        }
        return visible;
    };
    check("sparse grid follows bin coordinates on the bottom clamp plane", meshVisible(flat, 0, QColor(61, 46, 133), surface->foreground()));
    const auto bytesBeforeTop = stats->uploadedBytes.load();
    controller->updateSpectrum(QVector<double>(grid.pointCount(), std::numeric_limits<double>::max()));
    check("top reference frame presented", ready());
    const QImage flatTop = grab(QStringLiteral("02c-mesh-top-reference"));
    check("sparse grid follows the top clamp plane and leaves cell colors intact", meshVisible(flatTop, kSurfaceSize.z(), QColor(250, 224, 77), surface->foreground()));
    check("mesh uses the existing single height upload", stats->uploadedBytes.load() - bytesBeforeTop == grid.pointCount() * sizeof(float));
    auto *palette = window->property("palette").value<QObject *>();
    const QColor originalInk = palette->property("text").value<QColor>();
    const QColor changedInk("#ff99bb");
    const auto uploadsBeforeColor = stats->uploads.load();
    palette->setProperty("text", changedInk);
    const QImage recolored = grab(QStringLiteral("02d-palette-grid"));
    check("mesh follows palette text changes without a height upload", surface->foreground() == changedInk
        && meshVisible(recolored, kSurfaceSize.z(), QColor(250, 224, 77), changedInk) && stats->uploads.load() == uploadsBeforeColor);
    const QPointF axisPoint = surface->axisFrame().lines.first().pointAt(0.4) * recolored.devicePixelRatio();
    bool sameAxisInk = false;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            const QPoint pixel = axisPoint.toPoint() + QPoint(x, y);
            sameAxisInk |= recolored.rect().contains(pixel) && colorDifference(recolored.pixelColor(pixel), changedInk) < 20;
        }
    check("actual axis pixels and mesh use the same palette color", sameAxisInk);
    palette->setProperty("text", originalInk);

    bool spacingValid = true;
    const std::array<SurfaceGrid, 4> sizes{{{450, 200}, {640, 128}, {160, 80}, {400, 80}}};
    for (const auto candidate : sizes)
        for (const QVector3D extent : {kSurfaceSize, QVector3D(4, 2, 1.4f), QVector3D(2, 4, 1.4f)}) {
            const QVector2D step = surfaceMeshStep(candidate, extent);
            const float target = std::max(extent.x(), extent.y()) / 10;
            const QVector2D sample(extent.x() / (candidate.columns - 1), extent.y() / (candidate.rows - 1));
            spacingValid = spacingValid && step.x() >= 1 && step.y() >= 1
                && step.x() == std::round(step.x()) && step.y() == std::round(step.y())
                && std::abs(step.x() * sample.x() - target) <= sample.x() / 2 + 0.00001f
                && std::abs(step.y() * sample.y() - target) <= sample.y() / 2 + 0.00001f
                && step == surfaceMeshStep(candidate, extent * 2);
        }
    check("four grid sizes and rectangular display extents keep equal world spacing to half a sample", spacingValid);
    check("small input grids never use a sub-sample mesh step", surfaceMeshStep({2, 2}, kSurfaceSize) == QVector2D(1, 1));
    const auto validRevision = controller->preparedCount();
    check("invalid ranges leave display unchanged", !controller->setRange(100, 10) && !controller->setRange(-1, 100) && controller->preparedCount() == validRevision);
    controller->setRange(0, 0);
    controller->updateSpectrum({1.25, 2.5});
    check("short double frame is zero padded in row major order", ready()
        && surface->surface().heights.size() == grid.pointCount()
        && surface->surface().heights[0] == 0.5f && surface->surface().heights[1] == 1.0f
        && surface->surface().heights.back() == 0 && controller->raw().size() == 2
        && surface->surface().zMin == 0 && surface->surface().zMax == 2.5);
    controller->updateSpectrum({});
    check("empty frame clears the whole surface", ready() && surface->surface().zMin == 0
        && surface->surface().zMax == 1 && std::all_of(surface->surface().heights.cbegin(),
            surface->surface().heights.cend(), [](float h) { return h == 0; }));
    QVector<double> extra(grid.pointCount() + 2, 0.125);
    extra[1] = 0.75;
    extra[grid.pointCount()] = 999;
    controller->updateSpectrum(extra);
    check("long frame ignores excess values when computing auto range", ready()
        && surface->surface().zMin == 0.125 && surface->surface().zMax == 0.75);
    check("equal nonzero limits also mean full range", controller->setRange(42, 42)
        && ready() && surface->surface().zMin == 0.125 && surface->surface().zMax == 0.75);
    controller->setRange(0.25, 0.5);
    check("fractional Z bounds survive controls and reach axis labels", ready()
        && surface->axisFrame().scales[2].low == 0.25 && surface->axisFrame().scales[2].high == 0.5);
    controller->updateSpectrum({0, 4.398046511103e12, 2.199023255552e12});
    controller->setRange(0, 0);
    check("hardware scale double range is finite and untruncated", ready()
        && surface->surface().zMax == 4.398046511103e12 && surface->surface().heights[1] == 1);
    controller->setRange(30, 100);
    demo->generateFrame();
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
    SurfaceCamera direction;
    const float oldYaw = direction.yaw;
    direction.rotate(100, 0);
    check("right drag decreases camera azimuth", direction.yaw < oldYaw);
    direction.rotate(-100, 0);
    check("left drag reverses right drag without roll", direction.yaw == oldYaw && direction.pitch == 35);

    bool labelsReadable = true, labelsParallel = true, headsTowardAxes = true;
    bool worldPlanesValid = true, cornersProjected = true, foreshorteningSeen = false, facingOptimal = true;
    std::array<bool, 3> titleHeadChecked{}, tickHeadChecked{}, reverseReadingSeen{};
    QFont axesFont = QGuiApplication::font();
    axesFont.setPixelSize(13);
    int layoutsChecked = 0;
    const std::array<QVector3D, 3> directions{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    for (int yaw = -180; yaw < 180; yaw += 15)
        for (const float pitch : {-85.0f, -35.0f, -1.0f, 0.0f, 1.0f, 35.0f, 85.0f})
            for (const QSizeF size : {QSizeF(320, 200), QSizeF(800, 400), QSizeF(1100, 620)})
                for (const float zoom : {0.4f, 1.0f, 4.0f})
                    for (const auto range : {std::pair{30.0, 100.0}, std::pair{0.0, 65535.0}}) {
                        SurfaceCamera candidate;
                        candidate.yaw = static_cast<float>(yaw);
                        candidate.pitch = pitch;
                        candidate.zoom = zoom;
                        const auto view = candidate.view();
                        const QVector3D eye(view(2, 0), view(2, 1), view(2, 2));
                        const auto axes = SurfaceAxes::layout(candidate, size, grid, range.first, range.second, axesFont);
                        ++layoutsChecked;
                        for (qsizetype i = 0; i < axes.labels.size(); ++i) {
                            const auto &projected = axes.labels[i];
                            const auto &label = projected.object;
                            const auto footprint = projected.footprint();
                            labelsReadable = labelsReadable && QRectF(QPointF(), size).contains(footprint.boundingRect());
                            for (qsizetype j = i + 1; j < axes.labels.size(); ++j)
                                labelsReadable = labelsReadable && !projected.footprint(1).intersects(axes.labels[j].footprint(1));
                            const QPointF axisVector = SurfaceAxes::project(candidate, size, directions[label.axis])
                                - SurfaceAxes::project(candidate, size, QVector3D());
                            const QPointF baseline = projected.transform.map(QPointF(1, 0)) - projected.transform.map(QPointF());
                            const QPointF down = projected.transform.map(QPointF(0, 1)) - projected.transform.map(QPointF());
                            const double cross = baseline.x() * axisVector.y() - baseline.y() * axisVector.x();
                            const double axisLength = QLineF(QPointF(), axisVector).length();
                            const double baselineLength = QLineF(QPointF(), baseline).length();
                            const double downLength = QLineF(QPointF(), down).length();
                            labelsParallel = labelsParallel && std::abs(cross) < 0.0001 * axisLength * baselineLength;
                            reverseReadingSeen[label.axis] |= QPointF::dotProduct(baseline, axisVector) < 0;
                            // 直接比较字顶/字脚到宿主轴的垂距，不靠实现里的选侧符号自证。
                            const QPointF axisStart = SurfaceAxes::project(candidate, size, axes.axes[label.axis].start);
                            const auto distanceToAxis = [&](const QPointF &local) {
                                const QPointF offset = projected.transform.map(local) - axisStart;
                                return std::abs(offset.x() * axisVector.y() - offset.y() * axisVector.x()) / axisLength;
                            };
                            headsTowardAxes = headsTowardAxes
                                && distanceToAxis({0, -label.size.height() / 2}) < distanceToAxis({0, label.size.height() / 2});
                            (label.title ? titleHeadChecked : tickHeadChecked)[label.axis] = true;
                            const QVector3D normal = QVector3D::crossProduct(label.right, -label.down).normalized();
                            worldPlanesValid = worldPlanesValid && std::abs(label.right.length() - SurfaceAxes::kTextWorldUnit) < 0.000001
                                && std::abs(label.down.length() - SurfaceAxes::kTextWorldUnit) < 0.000001
                                && std::abs(QVector3D::dotProduct(label.right, label.down)) < 0.000001
                                && std::abs(QVector3D::dotProduct(normal, directions[label.axis])) < 0.000001
                                && std::abs(QVector3D::dotProduct(normal, label.center - axes.axes[label.axis].start)) < 0.000003;
                            for (const auto &corner : QPolygonF(label.localBounds()))
                                cornersProjected = cornersProjected && QLineF(projected.transform.map(corner),
                                    SurfaceAxes::project(candidate, size, label.worldAt(corner))).length() < 0.03;
                            foreshorteningSeen = foreshorteningSeen || baselineLength < 0.6 * downLength;
                            const float alongEye = QVector3D::dotProduct(directions[label.axis], eye);
                            const float bestFacing = std::sqrt(std::max(0.0f, 1 - alongEye * alongEye));
                            facingOptimal = facingOptimal && std::abs(QVector3D::dotProduct(normal, eye) - bestFacing) < 0.00001
                                && projected.transform.determinant() > 0;
                        }
                    }
    check("3024 layouts cover azimuth, pitch, zoom, window size and five-digit power range", layoutsChecked == 3024);
    check("projected label quadrilaterals stay inside viewport with a gap", labelsReadable);
    check("titles and ticks remain parallel to their host axes", labelsParallel);
    check("title and tick heads are closer to their axes than their feet on all three axes", headsTowardAxes
        && std::all_of(titleHeadChecked.begin(), titleHeadChecked.end(), [](bool value) { return value; })
        && std::all_of(tickHeadChecked.begin(), tickHeadChecked.end(), [](bool value) { return value; }));
    check("each axis reverses text reading direction when head placement requires it",
        std::all_of(reverseReadingSeen.begin(), reverseReadingSeen.end(), [](bool value) { return value; }));
    check("world text rectangles lie on planes containing their selected host axes", worldPlanesValid);
    check("all four label corners match the full world-to-screen projection", cornersProjected);
    check("side views foreshorten text instead of normalizing glyph width", foreshorteningSeen);
    check("text faces the camera as much as its axis constraint permits without mirroring", facingOptimal);
    // 仅测试投影加入 Roll，验证 Z 也能转到任意方向；产品相机仍保持无 Roll。
    bool rolledHeadsValid = true;
    double maxRolledOutside = 0;
    std::array<bool, 3> rolledAxesChecked{};
    int rolledLayouts = 0;
    const QSizeF rolledSize(1100, 620);
    for (int yaw = -180; yaw < 180; yaw += 15)
        for (const float pitch : {-85.0f, -35.0f, -1.0f, 0.0f, 1.0f, 35.0f, 85.0f})
            for (const float roll : {-170.0f, -90.0f, -30.0f, 0.0f, 30.0f, 90.0f, 170.0f}) {
                SurfaceCamera candidate;
                candidate.yaw = static_cast<float>(yaw);
                candidate.pitch = pitch;
                SurfaceAxes::Projection projection(candidate, rolledSize);
                QMatrix4x4 rotation;
                rotation.rotate(roll, 0, 0, 1);
                projection.matrix = candidate.projection(static_cast<float>(rolledSize.width() / rolledSize.height()))
                    * rotation * candidate.view();
                const auto scene = SurfaceAxes::makeScene(projection, grid, 30, 100, axesFont);
                const auto frame = SurfaceAxes::projectScene(scene, projection);
                ++rolledLayouts;
                for (const auto &axis : frame.axes) {
                    const QPointF outward = projection.vector(axis.down), anchor = projection.point(axis.start);
                    const double outwardLength = QLineF(QPointF(), outward).length();
                    if (outwardLength == 0) continue;
                    for (const float x : {-kSurfaceSize.x() / 2, kSurfaceSize.x() / 2})
                        for (const float y : {-kSurfaceSize.y() / 2, kSurfaceSize.y() / 2})
                            for (const float z : {0.0f, kSurfaceSize.z()})
                                maxRolledOutside = std::max(maxRolledOutside,
                                    QPointF::dotProduct(projection.point({x, y, z}) - anchor, outward) / outwardLength);
                }
                for (const auto &label : frame.labels) {
                    const auto &object = label.object;
                    const auto &axis = frame.axes[object.axis];
                    const QPointF anchor = projection.point(axis.start);
                    const QPointF along = projection.point(axis.end) - anchor;
                    const auto distanceToAxis = [&](const QPointF &local) {
                        const QPointF offset = label.transform.map(local) - anchor;
                        return std::abs(offset.x() * along.y() - offset.y() * along.x());
                    };
                    rolledHeadsValid &= distanceToAxis({0, -object.size.height() / 2})
                        < distanceToAxis({0, object.size.height() / 2}) && label.transform.determinant() > 0;
                    rolledAxesChecked[object.axis] = true;
                }
            }
    check("1176 rolled projections put every axis title and tick head toward its axis without mirroring", rolledLayouts == 1176
        && rolledHeadsValid && std::all_of(rolledAxesChecked.begin(), rolledAxesChecked.end(), [](bool value) { return value; }));
    // 垂距用逻辑像素度量，容差只吸收 float 世界投影的舍入误差。
    qInfo() << "Maximum rolled edge exterior error (logical pixels):" << maxRolledOutside;
    check("rolled projections select exterior edges for all three axes", maxRolledOutside < 0.001);
    SurfaceCamera edgeOn;
    edgeOn.yaw = 0;
    edgeOn.pitch = 0;
    const auto edgeAxes = SurfaceAxes::layout(edgeOn, QSizeF(1100, 620), grid, 30, 100, axesFont);
    check("edge-on X text is hidden while its axis remains", edgeAxes.scales.size() == 3 && !edgeAxes.lines.isEmpty()
        && std::none_of(edgeAxes.labels.begin(), edgeAxes.labels.end(), [](const auto &label) { return label.object.axis == 0; }));
    bool overheadReadable = true, underfootReadable = true, rolledFromVertical = true, exteriorAxes = true, endOnZHidden = true;
    for (int yaw = -180; yaw < 180; yaw += 15)
        for (const float pitch : {-85.0f, 85.0f}) {
            SurfaceCamera highView;
            highView.yaw = static_cast<float>(yaw);
            highView.pitch = pitch;
            const auto axes = SurfaceAxes::layout(highView, QSizeF(1100, 620), grid, 30, 100, axesFont);
            endOnZHidden = endOnZHidden && std::none_of(axes.labels.begin(), axes.labels.end(),
                [](const auto &label) { return label.object.axis == 2; });
            for (int axis = 0; axis < 2; ++axis) {
                const bool titleVisible = std::any_of(axes.labels.begin(), axes.labels.end(),
                    [&](const auto &label) { return label.object.axis == axis && label.object.title; });
                const auto tickCount = std::count_if(axes.labels.begin(), axes.labels.end(),
                    [&](const auto &label) { return label.object.axis == axis && !label.object.title; });
                (pitch > 0 ? overheadReadable : underfootReadable) &= titleVisible && tickCount >= 2;
                rolledFromVertical = rolledFromVertical && std::abs(axes.axes[axis].down.z()) < 0.1;
            }
            const SurfaceAxes::Projection projection(highView, QSizeF(1100, 620));
            for (const auto &axis : axes.axes) {
                const QPointF outward = projection.vector(axis.down);
                const QPointF anchor = projection.point(axis.start);
                for (const float x : {-kSurfaceSize.x() / 2, kSurfaceSize.x() / 2})
                    for (const float y : {-kSurfaceSize.y() / 2, kSurfaceSize.y() / 2})
                        for (const float z : {0.0f, kSurfaceSize.z()})
                            exteriorAxes = exteriorAxes && QPointF::dotProduct(projection.point({x, y, z}) - anchor, outward) < 0.01;
            }
        }
    check("overhead views retain both horizontal axis titles and ticks at all azimuths", overheadReadable);
    check("underneath views retain both horizontal axis titles and ticks at all azimuths", underfootReadable);
    check("horizontal text planes roll toward horizontal in overhead views", rolledFromVertical);
    check("selected edges support the outer projected box contour", exteriorAxes);
    check("nearly end-on Z labels do not degenerate into unreadable strokes", endOnZHidden);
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
    check("mouse drag and wheel reach item with corrected horizontal direction", surface->camera().yaw < beforeInput.yaw
        && surface->camera().pitch != beforeInput.pitch && surface->camera().zoom > beforeInput.zoom);
    check("input requests a draw", QTest::qWaitFor([&] { return stats->draws.load() > drawsBeforeInput; }, 5000));
    const QImage rotated = grab(QStringLiteral("03-rotated-zoomed"));
    check("rotation and zoom change image", rotated != plateau);
    check("camera does not upload spectrum again", stats->uploads.load() == uploadsBeforeInput);
    const SurfaceCamera savedCamera = surface->camera();

    pages->setProperty("currentIndex", 1);
    QTest::qWait(150);
    check("StackLayout hides item and closes controller gate", !surface->isVisible() && !viewport->property("presenting").toBool());
    const auto hiddenPrepared = controller->preparedCount(), hiddenUploads = stats->uploads.load();
    const auto hiddenDraws = stats->draws.load();
    for (int frame = 0; frame < 12; ++frame)
        demo->generateFrame();
    controller->setRange(20, 80);
    QTest::qWait(200);
    check("hidden input prepares and uploads no frames", controller->preparedCount() == hiddenPrepared
        && stats->uploads.load() == hiddenUploads && stats->draws.load() == hiddenDraws);
    pages->setProperty("currentIndex", 0);
    check("show presents latest received frame", ready() && stats->sourceFrame.load() == controller->receivedCount());
    check("show prepares only one latest snapshot", controller->preparedCount() == hiddenPrepared + 1);
    check("show preserves view", surface->camera().view() == savedCamera.view() && surface->camera().zoom == savedCamera.zoom);
    check("hidden range update restores current axis values", surface->axisFrame().scales[2].low == 20
        && surface->axisFrame().scales[2].high == 80);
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
    check("window hide closes controller gate", !viewport->property("presenting").toBool());
    const auto releasedPrepared = controller->preparedCount();
    for (int frame = 0; frame < 5; ++frame)
        demo->generateFrame();
    check("released window retains latest raw only", controller->preparedCount() == releasedPrepared);
    window->show();
    check("window re-exposed", QTest::qWaitForWindowExposed(window, 5000));
    check("new renderer uploads current snapshot", ready() && stats->created.load() > createdBeforeRelease
        && stats->sourceFrame.load() == controller->receivedCount());
    check("renderer recreation preserves camera", surface->camera().view() == savedCamera.view() && surface->camera().zoom == savedCamera.zoom);
    const QImage rebuilt = grab(QStringLiteral("06-resource-rebuilt"));
    check("resource recreation restores supersampling target", supersampled());
    surface->update();
    check("rebuilt image equals explicit repaint", grab(QStringLiteral("07-rebuilt-repaint")) == rebuilt);

    window->resize(940, 640);
    QTest::qWait(150);
    const QImage resized = grab(QStringLiteral("08-resized"));
    check("resizing rebuilds target at new size", resized.size() != rebuilt.size() && stats->sourceFrame.load() == controller->receivedCount());
    check("resized target still uses twice the physical dimensions", supersampled());
    const auto idleDraws = stats->draws.load();
    QTest::qWait(250);
    check("idle renderer does not spin", stats->draws.load() == idleDraws);
    window->showMinimized();
    check("minimizing closes controller gate", QTest::qWaitFor([&] { return !viewport->property("presenting").toBool(); }, 5000));
    const auto minimizedPrepared = controller->preparedCount();
    for (int frame = 0; frame < 5; ++frame)
        demo->generateFrame();
    check("minimized input prepares no frames", controller->preparedCount() == minimizedPrepared);
    window->showNormal();
    check("restoring minimized window presents latest", QTest::qWaitForWindowExposed(window, 5000)
        && ready() && stats->sourceFrame.load() == controller->receivedCount());
    check("minimizing preserves view", surface->camera().view() == savedCamera.view() && surface->camera().zoom == savedCamera.zoom);
    check("minimized window restores supersampling target", supersampled());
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
    controller->setRange(0, 65535);
    grab(QStringLiteral("09-five-digit-labels"));
    const QPoint rearStart = surface->mapToScene(QPointF(surface->width() / 2, surface->height() / 2)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, rearStart);
    QTest::mouseMove(window, rearStart + QPoint(420, 0), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, rearStart + QPoint(420, 0));
    controller->setRange(30, 100);
    grab(QStringLiteral("10-opposite-view"));
    surface->resetCamera();
    const QPoint lowStart = surface->mapToScene(QPointF(surface->width() / 2, surface->height() / 2)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, lowStart);
    QTest::mouseMove(window, lowStart + QPoint(-100, -65), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, lowStart + QPoint(-100, -65));
    grab(QStringLiteral("11-low-angle-3d-text"));
    surface->resetCamera();
    const QPoint topStart = surface->mapToScene(QPointF(surface->width() / 2, surface->height() / 2)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, topStart);
    QTest::mouseMove(window, topStart + QPoint(0, 125), 30);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, topStart + QPoint(0, 125));
    grab(QStringLiteral("12-overhead-axial-text"));
    // 左右两侧同一根水平轴的实际窗口回归图，对应用户报告的头/脚换边问题。
    controller->updateSpectrum(rawBefore);
    controller->setRange(0, 215);
    const auto grabSide = [&](const QString &name, const QPoint &drag) {
        surface->resetCamera();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, topStart);
        QTest::mouseMove(window, topStart + drag, 30);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, topStart + drag);
        return grab(name);
    };
    grabSide(QStringLiteral("12b-frequency-left"), QPoint(37, -45));
    grabSide(QStringLiteral("12c-frequency-right"), QPoint(-187, -45));
    // 复现用户指出阶梯的近水平放大视角，使用原型本身的原始演示帧。
    controller->updateSpectrum(rawBefore);
    controller->setRange(0, 220);
    const auto setCloseup = [&] {
        surface->resetCamera();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, topStart);
        QTest::mouseMove(window, topStart + QPoint(75, -75), 30);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, topStart + QPoint(75, -75));
        QWheelEvent closeupWheel(QPointF(topStart), QPointF(window->mapToGlobal(topStart)), QPoint(), QPoint(0, 2400),
                                Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window, &closeupWheel);
    };
    setCloseup();
    check("low-angle closeup uses unrounded source at maximum zoom", ready() && surface->camera().yaw == -85.0f
        && surface->camera().pitch == 5.0f && surface->camera().zoom == 4.0f && controller->raw() == rawBefore);
    const QImage closeup = grab(QStringLiteral("13-double-height-closeup"));
    // 连续小角度旋转实际绘制：超采样只改变像素覆盖，不上传新高度或保留历史帧。
    const auto rotationUploads = stats->uploads.load();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, topStart);
    bool rotationPresented = true;
    for (int step = 1; step <= 12; ++step) {
        const auto previousDraws = stats->draws.load();
        QTest::mouseMove(window, topStart + QPoint(step * 2, 0), 20);
        rotationPresented = QTest::qWaitFor([&] { return stats->draws.load() > previousDraws; }, 1000) && rotationPresented;
    }
    QTest::mouseMove(window, topStart, 20);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, topStart);
    check("successive small camera rotations draw without uploading heights", rotationPresented
        && stats->uploads.load() == rotationUploads && supersampled());
    // 从复位状态重建同一姿态，排除往返浮点累加误差对逐像素比较的影响。
    setCloseup();
    check("returning camera gives the same image without temporal history",
        grab(QStringLiteral("13b-rotation-return")) == closeup);
    controller->setRange(30, 100);
    grab(QStringLiteral("14-double-clamped-closeup"));
    surface->resetCamera();
    controller->setRange(30, 100);
    QTest::qWait(150);
    check("overview saved", window->grabWindow().save(output.filePath(QStringLiteral("overview.png"))));

    QJsonObject result{{"qt", QT_VERSION_STR}, {"backend", "Direct3D11"}, {"rows", grid.rows},
        {"antialiasing", "SSAA 2x width and height"}, {"devicePixelRatio", window->effectiveDevicePixelRatio()},
        {"targetWidth", surface->effectiveColorBufferSize().width()}, {"targetHeight", surface->effectiveColorBufferSize().height()},
        {"columns", grid.columns}, {"meshStepColumns", meshStep.x()}, {"meshStepRows", meshStep.y()}, {"checks", checks}, {"failures", failures},
        {"rendererCreations", static_cast<qint64>(stats->created.load())},
        {"topClampedVertices", static_cast<qint64>(tops)}, {"bottomClampedVertices", static_cast<qint64>(bottoms)}};
    QFile json(output.filePath(QStringLiteral("results.json")));
    if (!json.open(QIODevice::WriteOnly))
        return 2;
    json.write(QJsonDocument(result).toJson());
    return failures == 0 ? 0 : 1;
}
