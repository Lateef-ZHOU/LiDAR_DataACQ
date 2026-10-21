#pragma once
#include "UI/Chart/Surface/SurfaceState.h"
#include <QObject>
#include <QtQml/qqmlregistration.h>

// 独立程序的演示源。生产图表不知道波峰、计时器或演示帧的存在。
class DemoSource final : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The application supplies the demo grid.")
public:
    explicit DemoSource(SurfaceGrid grid) : grid_(grid) {}
    Q_INVOKABLE void generateFrame()
    {
        QVector<double> values(grid_.pointCount());
        const double center = 0.15 * std::sin(static_cast<double>(frame_++) * 0.11);
        for (int row = 0; row < grid_.rows; ++row) {
            const double y = 2.0 * row / (grid_.rows - 1) - 1.0;
            for (int col = 0; col < grid_.columns; ++col) {
                const double x = 2.0 * col / (grid_.columns - 1) - 1.0;
                values[row * grid_.columns + col] = 10.0
                    + 190.0 * std::exp(-14.0 * ((x - center) * (x - center) + 0.65 * y * y))
                    + 85.0 * std::exp(-24.0 * ((x + 0.55) * (x + 0.55) + (y - 0.4) * (y - 0.4)));
            }
        }
        Q_EMIT frameReady(std::move(values));
    }
Q_SIGNALS:
    void frameReady(QVector<double> values);
private:
    const SurfaceGrid grid_;
    quint64 frame_ = 0;
};
