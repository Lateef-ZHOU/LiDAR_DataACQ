#pragma once
#include "SurfaceItem.h"
#include <QObject>
#include <utility>

// 控制对象只持最新原谱、用户量程和面板寿命。没有演示源、窗口监听或钳值算法。
// QML 在数据/量程变化或恢复可见时调用 present；隐藏期间只覆盖最新原谱，不排绘制队列。
class SurfaceChart final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item CONSTANT)
    Q_PROPERTY(int rows READ rows CONSTANT)
    Q_PROPERTY(int columns READ columns CONSTANT)
    Q_PROPERTY(double valLo READ valLo WRITE setValLo NOTIFY rangeChanged)
    Q_PROPERTY(double valHi READ valHi WRITE setValHi NOTIFY rangeChanged)
    Q_PROPERTY(double valMin READ valMin CONSTANT)
    Q_PROPERTY(double valMax READ valMax CONSTANT)
    Q_PROPERTY(quint64 receivedCount READ receivedCount NOTIFY dataChanged)
    Q_PROPERTY(quint64 preparedCount READ preparedCount NOTIFY presented)
public:
    SurfaceChart(int rows, int columns, double maxPower, QObject *parent = nullptr)
        : QObject(parent), grid_{rows, columns}, maxPower_(maxPower), panel_(new SurfaceItem(grid_)) {}
    ~SurfaceChart() override { delete panel_; } // 宿主在销毁 QML 树前按 chartItems 摘还。
    QQuickItem *item() const { return panel_; }
    int rows() const { return grid_.rows; }
    int columns() const { return grid_.columns; }
    double valLo() const { return low_; }
    double valHi() const { return high_; }
    static double valMin() { return 0; }
    double valMax() const { return maxPower_; }
    void setValLo(double value) { setRange(value, high_); }
    void setValHi(double value) { setRange(low_, value); }
    const QVector<double> &raw() const { return raw_; }
    quint64 receivedCount() const { return received_; }
    quint64 preparedCount() const { return panel_->surface().revision; }
    qint64 lastPrepareNs() const { return prepareNs_; }

    Q_INVOKABLE bool setRange(double low, double high)
    {
        if (!std::isfinite(low) || !std::isfinite(high) || low < 0 || high < low || high > maxPower_)
            return false;
        if (low_ == low && high_ == high) return true;
        low_ = low;
        high_ = high;
        dirty_ = true;
        Q_EMIT rangeChanged();
        return true;
    }
    Q_INVOKABLE void present()
    {
        if (!dirty_) return;
        const qint64 start = surfaceNowNs();
        const bool accepted = panel_->setData(raw_, low_, high_, received_);
        prepareNs_ = surfaceNowNs() - start;
        dirty_ = false;
        if (accepted) Q_EMIT presented();
        else qWarning("Surface rejected nonfinite data or an unrepresentable range.");
    }
public Q_SLOTS:
    void updateSpectrum(QVector<double> values)
    {
        raw_ = std::move(values); // Qt 隐式共享；不经过 JavaScript 数组，不改源数据。
        ++received_;
        dirty_ = true;
        Q_EMIT dataChanged();
    }
Q_SIGNALS:
    void dataChanged();
    void rangeChanged();
    void presented();
private:
    const SurfaceGrid grid_;
    const double maxPower_;
    SurfaceItem *const panel_;
    QVector<double> raw_;
    double low_ = 0, high_ = 0; // 相等 = 全范围、不钳值（用户定）。
    quint64 received_ = 0;
    qint64 prepareNs_ = 0;
    bool dirty_ = true;
};
