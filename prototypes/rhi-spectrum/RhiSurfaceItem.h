#pragma once
#include "SurfaceController.h"
#include "SurfaceItem.h"
#include "SurfaceAxes.h"
#include <QPointer>

// 原型接线壳：控制器交高度快照，绘制层画曲面，注记层按相同相机投影。
class RhiSurfaceItem : public SurfaceItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SurfaceController *controller READ controller WRITE setController NOTIFY controllerChanged)
public:
    explicit RhiSurfaceItem(QQuickItem *parent = nullptr) : SurfaceItem(parent), axes_(new SurfaceAxesItem(this))
    {
        connect(this, &SurfaceItem::viewChanged, this, &RhiSurfaceItem::syncAxes);
        connect(this, &QQuickItem::widthChanged, this, &RhiSurfaceItem::syncAxes);
        connect(this, &QQuickItem::heightChanged, this, &RhiSurfaceItem::syncAxes);
    }
    SurfaceController *controller() const { return controller_; }
    const SurfaceAxes::Frame &axisFrame() const { return axes_->frame(); }
    void setController(SurfaceController *controller)
    {
        if (controller_ == controller)
            return;
        if (controller_)
            disconnect(controller_, nullptr, this, nullptr);
        controller_ = controller;
        if (controller_) {
            connect(controller_, &SurfaceController::surfaceReady, this, &RhiSurfaceItem::acceptSurface);
            connect(controller_, &QObject::destroyed, this, [this] { acceptSurface(); Q_EMIT controllerChanged(); });
        }
        acceptSurface();
        Q_EMIT controllerChanged();
    }
Q_SIGNALS:
    void controllerChanged();
private:
    void acceptSurface() { setSurface(controller_ ? controller_->prepared() : PreparedSurface{}); syncAxes(); }
    void syncAxes() { axes_->setView(camera(), surface(), size()); }
    QPointer<SurfaceController> controller_;
    SurfaceAxesItem *const axes_;
};
