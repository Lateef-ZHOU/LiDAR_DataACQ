#pragma once
#include "SurfaceState.h"
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <utility>

class SurfaceController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Pass the grid dimensions when creating the controller in C++.")
    Q_PROPERTY(int rows READ rows CONSTANT)
    Q_PROPERTY(int columns READ columns CONSTANT)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int zMin READ zMin NOTIFY stateChanged)
    Q_PROPERTY(int zMax READ zMax NOTIFY stateChanged)
    Q_PROPERTY(quint64 receivedCount READ receivedCount NOTIFY stateChanged)
    Q_PROPERTY(quint64 preparedCount READ preparedCount NOTIFY stateChanged)

public:
    explicit SurfaceController(SurfaceGrid grid, QObject *parent = nullptr) : QObject(parent), grid_(grid)
    {
        Q_ASSERT(grid_.rows >= 2 && grid_.columns >= 2);
        prepared_.grid = grid_;
        generateFrame();
    }
    int rows() const { return grid_.rows; }
    int columns() const { return grid_.columns; }
    bool active() const { return active_; }
    int zMin() const { return zMin_; }
    int zMax() const { return zMax_; }
    quint64 receivedCount() const { return receivedCount_; }
    quint64 preparedCount() const { return prepared_.revision; }
    const PreparedSurface &prepared() const { return prepared_; }
    const QVector<double> &raw() const { return raw_; }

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

    // GUI 线程接收有限的 double 高度（用户定）；保留小数，原始值不受显示量程影响。
    bool submitFrame(QVector<double> values)
    {
        if (values.size() != grid_.pointCount()
            || !std::all_of(values.cbegin(), values.cend(), [](double value) { return std::isfinite(value); }))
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
        QVector<double> values(grid_.pointCount());
        const double phase = static_cast<double>(receivedCount_) * 0.11;
        const double center = 0.15 * std::sin(phase);
        for (int row = 0; row < grid_.rows; ++row) {
            const double y = 2.0 * row / (grid_.rows - 1) - 1.0;
            for (int col = 0; col < grid_.columns; ++col) {
                const double x = 2.0 * col / (grid_.columns - 1) - 1.0;
                const double peak = 190.0 * std::exp(-14.0 * ((x - center) * (x - center) + 0.65 * y * y));
                const double shoulder = 85.0 * std::exp(-24.0 * ((x + 0.55) * (x + 0.55) + (y - 0.4) * (y - 0.4)));
                values[row * grid_.columns + col] = 10.0 + peak + shoulder;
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
        next.grid = grid_;
        next.heights.resize(raw_.size());
        next.revision = prepared_.revision + 1;
        next.sourceFrame = receivedCount_;
        next.zMin = zMin_;
        next.zMax = zMax_;
        const double lo = zMin_, hi = zMax_;
        for (qsizetype i = 0; i < raw_.size(); ++i) {
            // 在 double 中钳值和归一化，只将 [0, 1] 的显示高度交为 GPU float。
            next.heights[i] = static_cast<float>((std::clamp(raw_[i], lo, hi) - lo) / (hi - lo));
        }
        prepared_ = std::move(next);
        dirty_ = false;
        Q_EMIT surfaceReady();
        Q_EMIT stateChanged();
    }

    const SurfaceGrid grid_;
    bool active_ = false;
    bool dirty_ = true;
    int zMin_ = 0, zMax_ = 220;
    quint64 receivedCount_ = 0;
    QVector<double> raw_;
    PreparedSurface prepared_;
};
