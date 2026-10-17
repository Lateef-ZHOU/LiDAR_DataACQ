#pragma once
#include "SurfaceController.h"
#include "Chart/Surface/SurfaceItem.h"
#include <QPointer>

// 独立合成源的 QML 接线壳；网格、相机和 renderer 与主程序 Beta 共用。
class RhiSurfaceItem : public SurfaceItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SurfaceController *controller READ controller WRITE setController NOTIFY controllerChanged)
public:
    explicit RhiSurfaceItem(QQuickItem *parent = nullptr) : SurfaceItem(parent) {}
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
            connect(controller_, &QObject::destroyed, this, [this] { setSurface({}); Q_EMIT controllerChanged(); });
        }
        acceptSurface();
        Q_EMIT controllerChanged();
    }
Q_SIGNALS:
    void controllerChanged();
private:
    void acceptSurface() { setSurface(controller_ ? controller_->prepared() : PreparedSurface{}); }
    QPointer<SurfaceController> controller_;
};
