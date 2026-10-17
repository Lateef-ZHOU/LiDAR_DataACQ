#pragma once
#include "SurfaceState.h"
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <utility>

class SurfaceController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int zMin READ zMin NOTIFY stateChanged)
    Q_PROPERTY(int zMax READ zMax NOTIFY stateChanged)
    Q_PROPERTY(quint64 receivedCount READ receivedCount NOTIFY stateChanged)
    Q_PROPERTY(quint64 preparedCount READ preparedCount NOTIFY stateChanged)

public:
    explicit SurfaceController(QObject *parent = nullptr) : QObject(parent) { generateFrame(); }
    bool active() const { return active_; }
    int zMin() const { return zMin_; }
    int zMax() const { return zMax_; }
    quint64 receivedCount() const { return receivedCount_; }
    quint64 preparedCount() const { return prepared_.revision; }
    const PreparedSurface &prepared() const { return prepared_; }
    const QVector<quint64> &raw() const { return raw_; }

    void setActive(bool active)
    {
        if (active_ == active)
            return;
        active_ = active;
        prepareIfVisible();
        Q_EMIT activeChanged();
    }

    Q_INVOKABLE bool setRange(int lo, int hi)
    {
        if (lo < 0 || hi <= lo)
            return false;
        if (lo == zMin_ && hi == zMax_)
            return true;
        zMin_ = lo;
        zMax_ = hi;
        dirty_ = true;
        prepareIfVisible();
        Q_EMIT stateChanged();
        return true;
    }

    // GUI 线程接收完整的一帧；调用者交值，原始整数谱不受显示量程影响。
    bool submitFrame(QVector<quint64> values)
    {
        if (values.size() != SurfaceGrid{}.pointCount())
            return false;
        raw_ = std::move(values);
        ++receivedCount_;
        dirty_ = true;
        prepareIfVisible();
        Q_EMIT stateChanged();
        return true;
    }

    Q_INVOKABLE void generateFrame()
    {
        QVector<quint64> values(SurfaceGrid{}.pointCount());
        const double phase = static_cast<double>(receivedCount_) * 0.11;
        const double center = 0.15 * std::sin(phase);
        for (int row = 0; row < SurfaceGrid{}.rows; ++row) {
            const double y = 2.0 * row / (SurfaceGrid{}.rows - 1) - 1.0;
            for (int col = 0; col < SurfaceGrid{}.columns; ++col) {
                const double x = 2.0 * col / (SurfaceGrid{}.columns - 1) - 1.0;
                const double peak = 190.0 * std::exp(-14.0 * ((x - center) * (x - center) + 0.65 * y * y));
                const double shoulder = 85.0 * std::exp(-24.0 * ((x + 0.55) * (x + 0.55) + (y - 0.4) * (y - 0.4)));
                values[row * SurfaceGrid{}.columns + col] = static_cast<quint64>(10.0 + peak + shoulder);
            }
        }
        submitFrame(std::move(values));
    }

Q_SIGNALS:
    void activeChanged();
    void stateChanged();
    void surfaceReady();

private:
    void prepareIfVisible()
    {
        if (!active_ || !dirty_)
            return;
        PreparedSurface next;
        next.heights.resize(raw_.size());
        next.revision = prepared_.revision + 1;
        next.sourceFrame = receivedCount_;
        next.zMin = zMin_;
        next.zMax = zMax_;
        const auto lo = static_cast<quint64>(zMin_), hi = static_cast<quint64>(zMax_);
        for (qsizetype i = 0; i < raw_.size(); ++i) {
            // 先以整数钳位和减下限，再转 float，GPU 收到的就是待画的高度。
            next.heights[i] = static_cast<float>(std::clamp(raw_[i], lo, hi) - lo) / static_cast<float>(hi - lo);
        }
        prepared_ = std::move(next);
        dirty_ = false;
        Q_EMIT surfaceReady();
        Q_EMIT stateChanged();
    }

    bool active_ = false;
    bool dirty_ = true;
    int zMin_ = 0, zMax_ = 220;
    quint64 receivedCount_ = 0;
    QVector<quint64> raw_;
    PreparedSurface prepared_;
};
