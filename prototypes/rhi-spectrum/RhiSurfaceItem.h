#pragma once
#include "SurfaceController.h"
#include <QMouseEvent>
#include <QPointer>
#include <QQuickRhiItem>
#include <QWheelEvent>
#include <memory>

class RhiSurfaceItem : public QQuickRhiItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SurfaceController *controller READ controller WRITE setController NOTIFY controllerChanged)

public:
    explicit RhiSurfaceItem(QQuickItem *parent = nullptr) : QQuickRhiItem(parent)
    {
        setAcceptedMouseButtons(Qt::LeftButton);
    }
    SurfaceController *controller() const { return controller_; }
    void setController(SurfaceController *controller)
    {
        if (controller_ == controller)
            return;
        if (controller_)
            disconnect(controller_, nullptr, this, nullptr);
        controller_ = controller;
        if (controller_) {
            connect(controller_, &SurfaceController::surfaceReady, this, &RhiSurfaceItem::acceptSurface);
            connect(controller_, &QObject::destroyed, this, [this] {
                surface_ = {};
                update();
                Q_EMIT controllerChanged();
            });
        }
        acceptSurface();
        Q_EMIT controllerChanged();
    }
    const PreparedSurface &surface() const { return surface_; }
    const SurfaceCamera &camera() const { return camera_; }
    std::shared_ptr<SurfaceRenderStats> stats() const { return stats_; }
    Q_INVOKABLE void resetCamera() { camera_ = {}; update(); }

Q_SIGNALS:
    void controllerChanged();

protected:
    QQuickRhiItemRenderer *createRenderer() override;
    void mousePressEvent(QMouseEvent *event) override
    {
        lastMouse_ = event->position();
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton))
            return;
        const QPointF delta = event->position() - lastMouse_;
        lastMouse_ = event->position();
        camera_.rotate(static_cast<float>(delta.x()), static_cast<float>(delta.y()));
        update();
        event->accept();
    }
    void mouseReleaseEvent(QMouseEvent *event) override { event->accept(); }
    void wheelEvent(QWheelEvent *event) override
    {
        camera_.scale(static_cast<float>(event->angleDelta().y()) / 120.0f);
        update();
        event->accept();
    }

private:
    void acceptSurface()
    {
        // QVector 值拷贝共享只读存储；控制层下次另造一份，渲染线程不读控制器。
        surface_ = controller_ ? controller_->prepared() : PreparedSurface{};
        update();
    }
    QPointer<SurfaceController> controller_;
    PreparedSurface surface_;
    SurfaceCamera camera_;
    QPointF lastMouse_;
    const std::shared_ptr<SurfaceRenderStats> stats_ = std::make_shared<SurfaceRenderStats>();
};
