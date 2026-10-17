#pragma once
#include "Chart/Surface/SurfaceItem.h"
#include <QObject>
#include <algorithm>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

// Beta 高度面的控制层。与 VTK 谱图接同一份只读谱，不更改 worker、算法或落盘载体。
// 隐藏时只留最新谱；可见时在 GUI 线程钳值，renderer 只接归一化后的高度。
class BetaSurfaceChart final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item CONSTANT)
    Q_PROPERTY(qlonglong valLo READ valLo WRITE setValLo NOTIFY rangeChanged)
    Q_PROPERTY(qlonglong valHi READ valHi WRITE setValHi NOTIFY rangeChanged)
    Q_PROPERTY(qlonglong valMin READ valMin CONSTANT)
    Q_PROPERTY(qlonglong valMax READ valMax CONSTANT)

public:
    BetaSurfaceChart(int rows, int columns, qlonglong maxPower, QObject *parent = nullptr)
        : QObject(parent), grid_{rows, columns}, maxPower_(maxPower), panel_(new SurfaceItem)
    {
        spec_ = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
        spec_->SetNumberOfValues(grid_.pointCount());
        spec_->Fill(0);
    }
    ~BetaSurfaceChart() override { delete panel_; } // 宿主先按 chartItems 摘回，图表自己销毁。
    QQuickItem *item() const { return panel_; }
    qlonglong valLo() const { return lo_; }
    qlonglong valHi() const { return hi_; }
    static qlonglong valMin() { return 0; }
    qlonglong valMax() const { return maxPower_; }
    void setValLo(qlonglong value) { setRange(value, hi_); }
    void setValHi(qlonglong value) { setRange(lo_, value); }
    quint64 receivedCount() const { return received_; }
    quint64 preparedCount() const { return prepared_; }
    qint64 lastPrepareNs() const { return prepareNs_; }

    Q_INVOKABLE bool setRange(qlonglong lo, qlonglong hi)
    {
        if (lo < 0 || hi < lo || hi > maxPower_)
            return false;
        if (lo_ == lo && hi_ == hi)
            return true;
        lo_ = lo;
        hi_ = hi;
        dirty_ = true;
        prepare();
        Q_EMIT rangeChanged();
        return true;
    }
    Q_INVOKABLE void setVisibleToUser(bool visible)
    {
        visible_ = visible;
        prepare();
    }

public Q_SLOTS:
    void updateSpectrum(vtkSmartPointer<vtkUnsignedLongLongArray> spectrum)
    {
        if (!spectrum || spectrum->GetNumberOfComponents() != 1 || spectrum->GetNumberOfValues() != grid_.pointCount())
            return;
        spec_ = std::move(spectrum);
        ++received_;
        dirty_ = true;
        prepare();
    }

Q_SIGNALS:
    void rangeChanged();

private:
    void prepare()
    {
        if (!visible_ || !dirty_)
            return;
        const qint64 start = surfaceNowNs();
        const auto *raw = spec_->GetPointer(0);
        quint64 low = static_cast<quint64>(lo_), high = static_cast<quint64>(hi_);
        // 与现有谱图输入语义一致：两端相等 = 按本帧值域自适应。
        if (lo_ == hi_) {
            const auto bounds = std::minmax_element(raw, raw + grid_.pointCount());
            low = *bounds.first;
            high = *bounds.second;
        }
        const float span = static_cast<float>(std::max<quint64>(1, high - low));
        PreparedSurface next;
        next.heights.resize(grid_.pointCount());
        next.revision = ++prepared_;
        next.sourceFrame = received_;
        next.grid = grid_;
        for (int i = 0; i < grid_.pointCount(); ++i)
            next.heights[i] = static_cast<float>(std::clamp<quint64>(raw[i], low, high) - low) / span;
        panel_->setSurface(std::move(next));
        dirty_ = false;
        prepareNs_ = surfaceNowNs() - start;
    }

    const SurfaceGrid grid_;
    const qlonglong maxPower_;
    SurfaceItem *const panel_;
    vtkSmartPointer<vtkUnsignedLongLongArray> spec_;
    qlonglong lo_ = 0, hi_ = 0;
    quint64 received_ = 0, prepared_ = 0;
    qint64 prepareNs_ = 0;
    bool visible_ = false, dirty_ = true;
};
