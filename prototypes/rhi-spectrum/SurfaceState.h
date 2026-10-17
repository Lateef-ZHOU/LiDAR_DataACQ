#pragma once
#include <QMatrix4x4>
#include <QVector>
#include <QVector3D>
#include <QtMath>
#include <algorithm>
#include <atomic>
#include <cmath>

// 与当前最大谱同尺寸；原型只验证规则网格，不引入 VTK 容器或设备依赖。
struct SurfaceGrid
{
    static constexpr int rows = 450;
    static constexpr int columns = 200;
    static constexpr int pointCount = rows * columns;
};

struct PreparedSurface
{
    QVector<float> heights;
    quint64 revision = 0;
    quint64 sourceFrame = 0;
};

struct SurfaceCamera
{
    float yaw = -55.0f;
    float pitch = 35.0f;
    float zoom = 1.0f;

    void rotate(float dx, float dy)
    {
        yaw = std::remainder(yaw + dx * 0.4f, 360.0f);
        // 原型暂定上下俯仰，避开视线与世界上向平行的极点；不存 Roll。
        pitch = std::clamp(pitch + dy * 0.4f, -85.0f, 85.0f);
    }

    void scale(float steps) { zoom = std::clamp(zoom * std::pow(1.12f, steps), 0.4f, 4.0f); }

    QMatrix4x4 view() const
    {
        const float az = qDegreesToRadians(yaw), el = qDegreesToRadians(pitch);
        const QVector3D target(0.0f, 0.0f, 0.55f);
        const QVector3D direction(std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el));
        QMatrix4x4 result;
        result.lookAt(target + direction * 6.0f, target, QVector3D(0.0f, 0.0f, 1.0f));
        return result;
    }

    QMatrix4x4 projection(float aspect) const
    {
        // 正交投影让所有 Z 向边保持屏幕竖直；缩放只改视域，不改变上向。
        const float halfHeight = 1.8f / zoom;
        QMatrix4x4 result;
        result.ortho(-halfHeight * aspect, halfHeight * aspect, -halfHeight, halfHeight, 0.1f, 20.0f);
        return result;
    }
};

// 只用于原型验收的跨线程计数，业务状态仍只在 synchronize 交接。
struct SurfaceRenderStats
{
    std::atomic<quint64> created{0}, destroyed{0}, draws{0}, uploads{0};
    std::atomic<quint64> sourceFrame{0}, revision{0};
    std::atomic<int> backend{0};
};
