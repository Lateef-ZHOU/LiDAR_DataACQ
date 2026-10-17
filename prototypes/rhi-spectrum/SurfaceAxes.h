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

// 原型坐标注记：文字基线平行于宿主轴的屏幕投影，字号固定；翻转半圈避免倒字（用户定）。
// 只画边界上的三根轴，不叠加穿过曲面的背面网格，也不参与鼠标拾取。
namespace SurfaceAxes {
struct Scale { QString title; double low, high; QVector<double> ticks; };
struct Label {
    QString text;
    QPointF center;
    QSizeF size;
    qreal rotation;
    int axis;
    bool title;

    QRectF localBounds() const { return {QPointF(-size.width() / 2, -size.height() / 2), size}; }
    QTransform transform() const { return QTransform().translate(center.x(), center.y()).rotate(rotation); }
    QPolygonF footprint(qreal padding = 0) const
    {
        return transform().map(QPolygonF(localBounds().adjusted(-padding, -padding, padding, padding)));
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
    const auto screen = [&](const QVector3D &p) { return project(camera, size, p); };
    const float frontX = std::cos(qDegreesToRadians(camera.yaw)) >= 0 ? 1.0f : -1.0f;
    const float frontY = std::sin(qDegreesToRadians(camera.yaw)) >= 0 ? 1.0f : -1.0f;
    QVector3D left(-1, -1, 0);
    for (const float x : {-1.0f, 1.0f})
        for (const float y : {-1.0f, 1.0f})
            if (screen({x, y, 0}).x() < screen(left).x()) left = {x, y, 0};
    const std::array<QVector3D, 3> start{{{-1, frontY, 0}, {frontX, -1, 0}, left}};
    const std::array<QVector3D, 3> end{{{1, frontY, 0}, {frontX, 1, 0}, left + QVector3D(0, 0, kSurfaceHeight)}};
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
        qreal rotation = qRadiansToDegrees(std::atan2(line.dy(), line.dx()));
        if (rotation > 90) rotation -= 180;
        if (rotation < -90) rotation += 180;
        // 竖直方向统一从下往上读，避免 Z 投影的浮点尾差让文字来回翻半圈。
        if (std::abs(line.dx()) < 0.00001 * line.length()) rotation = -90;
        QPointF outward(-1, 0);
        if (axis != 2) {
            outward = QPointF(-line.dy(), line.dx()) / line.length();
            if (QPointF::dotProduct(outward, line.center() - screen({0, 0, 0})) < 0) outward = -outward;
        }
        const auto label = [&](const QString &text, const QPointF &anchor, double offset, bool title) {
            const QSizeF textSize(metrics.horizontalAdvance(text) + 6, metrics.height() + 2);
            // 文字沿轴，法向占用只取字高，与数字位数无关。
            const QPointF center = anchor + outward * (offset + textSize.height() / 2);
            return Label{text, center, textSize, rotation, axis, title};
        };
        double tickOutreach = 0;
        for (qsizetype i = 0; i < scale.ticks.size(); ++i) {
            const double value = scale.ticks[i];
            const float fraction = static_cast<float>((value - scale.low) / (scale.high - scale.low));
            const QPointF anchor = screen(start[axis] + (end[axis] - start[axis]) * fraction);
            frame.lines.append(QLineF(anchor, anchor + outward * 5));
            const auto text = label(QString::number(value, 'f', 0), anchor, 12, false);
            tickOutreach = std::max(tickOutreach, text.size.height());
            (i == 0 || i + 1 == scale.ticks.size() ? endpoints : interiors).append(text);
        }
        titles.append(label(scale.title, line.center(), 18 + tickOutreach, true));
    }
    // 先保证轴名与端点，再放中间刻度；视线沿某根轴或大幅缩放时不强塞重叠/越界文字。
    const auto place = [&](const QVector<Label> &candidates) {
        for (const auto &candidate : candidates) {
            if (!viewport.contains(candidate.footprint().boundingRect())) continue;
            // 用转过的矩形判断相交；其屏幕包围盒在斜轴上会大得多，容易误删可读刻度。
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
            painter->setWorldTransform(label.transform(), true);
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
