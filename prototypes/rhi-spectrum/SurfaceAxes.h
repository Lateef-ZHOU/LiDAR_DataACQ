#pragma once
#include "SurfaceState.h"
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLineF>
#include <QPainter>
#include <QPolygonF>
#include <QQuickPaintedItem>
#include <QTransform>
#include <QVariant>
#include <array>

// 原型坐标注记：文字属于包含宿主轴的三维平面，字宽和字高都随相机投影（用户定）。
// 只画边界上的三根轴，不叠加穿过曲面的背面网格，也不参与鼠标拾取。
namespace SurfaceAxes {
struct Scale { QString title; double low, high; QVector<double> ticks; };
inline constexpr float kTextWorldUnit = 0.01f; // 字体坐标统一换成世界长度，保留侧视压缩与缩放。
struct Label {
    QString text;
    QSizeF size;
    QVector3D center, right, down;
    QTransform projected;
    int axis;
    bool title;

    QRectF localBounds() const { return {QPointF(-size.width() / 2, -size.height() / 2), size}; }
    QVector3D worldAt(const QPointF &p) const
    {
        return center + right * static_cast<float>(p.x()) + down * static_cast<float>(p.y());
    }
    QPolygonF footprint(qreal padding = 0) const
    {
        return projected.map(QPolygonF(localBounds().adjusted(-padding, -padding, padding, padding)));
    }
};
struct Frame { QVector<QLineF> lines; QVector<Label> labels; QVector<Scale> scales; };

inline QPointF project(const SurfaceCamera &camera, const QSizeF &size, const QVector3D &world)
{
    const auto ndc = (camera.projection(static_cast<float>(size.width() / size.height())) * camera.view()).map(world);
    // GUI 的左上原点；GPU 后端的 clipSpaceCorrMatrix 与纹理翻转由 QRhi / Qt Quick 处理。
    return {(ndc.x() + 1) * size.width() / 2, (1 - ndc.y()) * size.height() / 2};
}

inline QVector<double> ticks(double low, double high, int target)
{
    QVector<double> values{low};
    if (!(high > low)) return values;
    const double rough = (high - low) / std::max(2, target);
    const double magnitude = std::pow(10.0, std::floor(std::log10(rough)));
    const double normalized = rough / magnitude;
    const double step = std::max(1.0, magnitude * (normalized <= 1 ? 1 : normalized <= 2 ? 2 : normalized <= 5 ? 5 : 10));
    const double first = std::ceil(low / step);
    for (int i = 0; i < 16; ++i) {
        const double value = (first + i) * step;
        if (value >= high) break;
        if (value > low) values.append(value);
    }
    values.append(high); // 末档是下标上界，例如 199，不把维度 200 画成最后一格。
    return values;
}

inline Frame layout(const SurfaceCamera &camera, const QSizeF &size, SurfaceGrid grid,
                    double zMin, double zMax, const QFont &font)
{
    Frame frame;
    if (size.width() < 1 || size.height() < 1) return frame;
    const auto matrix = camera.projection(static_cast<float>(size.width() / size.height())) * camera.view();
    const auto screen = [&](const QVector3D &p) {
        const auto ndc = matrix.map(p);
        return QPointF((ndc.x() + 1) * size.width() / 2, (1 - ndc.y()) * size.height() / 2);
    };
    const auto screenVector = [&](const QVector3D &v) {
        const auto ndc = matrix.mapVector(v);
        return QPointF(ndc.x() * size.width() / 2, -ndc.y() * size.height() / 2);
    };
    const float frontX = std::cos(qDegreesToRadians(camera.yaw)) >= 0 ? 1.0f : -1.0f;
    const float frontY = std::sin(qDegreesToRadians(camera.yaw)) >= 0 ? 1.0f : -1.0f;
    QVector3D left(-1, -1, 0);
    for (const float x : {-1.0f, 1.0f})
        for (const float y : {-1.0f, 1.0f})
            if (screen({x, y, 0}).x() < screen(left).x()) left = {x, y, 0};
    const std::array<QVector3D, 3> start{{{-1, frontY, 0}, {frontX, -1, 0}, left}};
    const std::array<QVector3D, 3> end{{{1, frontY, 0}, {frontX, 1, 0}, left + QVector3D(0, 0, kSurfaceHeight)}};
    // X/Y 的文字在各自的竖直侧平面，沿 -Z 放到轴外。Z 选左角相邻、投影更展开的侧面。
    const QVector3D outsideX(left.x(), 0, 0), outsideY(0, left.y(), 0);
    const QVector3D zOutside = screen(left + outsideX).x() < screen(left + outsideY).x() ? outsideX : outsideY;
    const std::array<QVector3D, 3> outside{{{0, 0, -1}, {0, 0, -1}, zOutside}};
    frame.scales = {{QStringLiteral("频点 (下标)"), 0, static_cast<double>(grid.columns - 1), {}},
                    {QStringLiteral("距离门 (下标)"), 0, static_cast<double>(grid.rows - 1), {}},
                    {QStringLiteral("功率谱值"), zMin, zMax, {}}};
    const QFontMetricsF metrics(font);
    const QRectF viewport(QPointF(3, 3), size - QSizeF(6, 6));
    QVector<Label> endpoints, interiors, titles;
    for (int axis = 0; axis < 3; ++axis) {
        const QPointF a = screen(start[axis]), b = screen(end[axis]);
        const QLineF line(a, b);
        frame.lines.append(line);
        auto &scale = frame.scales[axis];
        scale.ticks = ticks(scale.low, scale.high, std::clamp(static_cast<int>(line.length() / 50), 3, 6));
        // 轴端点几乎重合时没有可读方向；不把标题和所有刻度堆在同一点。
        if (line.length() < 1) continue;
        const QVector3D right = (end[axis] - start[axis]).normalized() * kTextWorldUnit;
        const QVector3D offsetDirection = outside[axis] * kTextWorldUnit;
        const QVector3D down = axis == 2 ? -offsetDirection : offsetDirection;
        // 正交相机下整个文字平面的三维投影是仿射变换；不把投影基向量归一化成屏幕旋转。
        // 方向直接过线性部分，避免短基向量用两个大屏幕坐标相减时丢失精度。
        const QPointF projectedRight = screenVector(right);
        const QPointF projectedDown = screenVector(down);
        const double area = std::abs(projectedRight.x() * projectedDown.y() - projectedRight.y() * projectedDown.x());
        const double longest = std::max(QLineF(QPointF(), projectedRight).length(), QLineF(QPointF(), projectedDown).length());
        // 快压成一条线时隐藏文字，轴线与刻度仍在；不放大薄的一向来抵消三维效果。
        const bool textVisible = longest > 0 && metrics.height() * area / longest >= 3;
        const auto label = [&](const QString &text, const QVector3D &anchor, double offset, bool title) {
            const QSizeF textSize(metrics.horizontalAdvance(text) + 6, metrics.height() + 2);
            Label result{text, textSize, anchor + offsetDirection * static_cast<float>(offset + textSize.height() / 2),
                         right, down, {}, axis, title};
            const QPointF center = screen(result.center);
            result.projected = QTransform(projectedRight.x(), projectedRight.y(), projectedDown.x(), projectedDown.y(), center.x(), center.y());
            return result;
        };
        double tickOutreach = 0;
        for (qsizetype i = 0; i < scale.ticks.size(); ++i) {
            const double value = scale.ticks[i];
            const float fraction = static_cast<float>((value - scale.low) / (scale.high - scale.low));
            const QVector3D anchor = start[axis] + (end[axis] - start[axis]) * fraction;
            frame.lines.append(QLineF(screen(anchor), screen(anchor + offsetDirection * 5)));
            const auto text = label(QString::number(value, 'f', 0), anchor, 12, false);
            tickOutreach = std::max(tickOutreach, text.size.height());
            if (textVisible) (i == 0 || i + 1 == scale.ticks.size() ? endpoints : interiors).append(text);
        }
        if (textVisible) titles.append(label(scale.title, (start[axis] + end[axis]) / 2, 18 + tickOutreach, true));
    }
    // 先保证轴名与端点，再放中间刻度；视线沿某根轴或大幅缩放时不强塞重叠/越界文字。
    const auto place = [&](const QVector<Label> &candidates) {
        for (const auto &candidate : candidates) {
            if (!viewport.contains(candidate.footprint().boundingRect())) continue;
            // 使用整个文字平面的投影四边形，保留剪切/压缩；大包围盒会误删可读刻度。
            const auto padded = candidate.footprint(3);
            bool overlaps = false;
            for (const auto &placed : frame.labels)
                overlaps = overlaps || padded.intersects(placed.footprint());
            if (!overlaps) frame.labels.append(candidate);
        }
    };
    place(titles);
    // Z 端点决定钳值的含义；共享投影角点的 X/Y 端点不能把它挤掉。
    std::stable_sort(endpoints.begin(), endpoints.end(), [](const Label &a, const Label &b) { return a.axis > b.axis; });
    place(endpoints);
    place(interiors);
    return frame;
}
}

class SurfaceAxesItem final : public QQuickPaintedItem
{
public:
    explicit SurfaceAxesItem(QQuickItem *parent) : QQuickPaintedItem(parent)
    {
        setObjectName(QStringLiteral("surfaceAxes"));
        setAcceptedMouseButtons(Qt::NoButton);
        setZ(1);
        font_ = QGuiApplication::font();
        font_.setPixelSize(13);
        connect(this, &QQuickItem::paletteChanged, this, &SurfaceAxesItem::syncPalette);
        syncPalette();
    }
    void setView(const SurfaceCamera &camera, const PreparedSurface &surface, const QSizeF &size)
    {
        if (camera_.view() == camera.view() && camera_.zoom == camera.zoom && grid_ == surface.grid
            && low_ == surface.zMin && high_ == surface.zMax && size == this->size()) return;
        camera_ = camera;
        grid_ = surface.grid;
        low_ = surface.zMin;
        high_ = surface.zMax;
        setSize(size);
        frame_ = SurfaceAxes::layout(camera_, size, grid_, low_, high_, font_);
        update();
    }
    const SurfaceAxes::Frame &frame() const { return frame_; }
    void paint(QPainter *painter) override
    {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setRenderHint(QPainter::TextAntialiasing);
        painter->setFont(font_);
        painter->setPen(QPen(foreground_, 1.2));
        for (const auto &line : frame_.lines) painter->drawLine(line);
        for (const auto &label : frame_.labels) {
            painter->save();
            painter->setWorldTransform(label.projected, true);
            painter->fillRect(label.localBounds(), background_);
            painter->drawText(label.localBounds(), Qt::AlignCenter, label.text);
            painter->restore();
        }
    }
private:
    void syncPalette()
    {
        auto *palette = qvariant_cast<QObject *>(property("palette"));
        foreground_ = palette->property("text").value<QColor>();
        background_ = palette->property("base").value<QColor>();
        background_.setAlpha(230);
        update();
    }
    SurfaceCamera camera_;
    SurfaceGrid grid_;
    double low_ = 0, high_ = 0;
    QFont font_;
    QColor foreground_, background_;
    SurfaceAxes::Frame frame_;
};
