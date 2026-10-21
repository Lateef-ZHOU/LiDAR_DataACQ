#pragma once
// 仅供探针调用真实 QML 控制器，不拥有数据、量程或绘图器。
#include "UI/Chart/Surface/SurfaceItem.h"
#include <QElapsedTimer>
#include <QJSValue>
#include <QObject>
#include <QVariant>

// Repeater/Loader 生成的页面属于视觉树，不保证属于窗口的 QObject 子树。
template<class T>
QList<T *> visualItems(QQuickItem *root, const QString &name = {})
{
    QList<T *> result;
    if (auto *item = qobject_cast<T *>(root); item && (name.isEmpty() || item->objectName() == name))
        result.append(item);
    for (auto *child : root->childItems()) result.append(visualItems<T>(child, name));
    return result;
}

// 排版观察口属于验收工具，不挂到业务绘图器接口上。
inline const SurfaceAxes::Frame &surfaceAxisFrame(SurfaceItem *item)
{
    auto *axes = item->findChild<QQuickItem *>(QStringLiteral("surfaceAxes"));
    Q_ASSERT(axes);
    return static_cast<SurfaceAxesItem *>(axes)->frame();
}

class SurfaceTestAccess
{
public:
    explicit SurfaceTestAccess(QObject *object) : object_(object) { Q_ASSERT(object_); }
    SurfaceItem *item() const { return object_->findChild<SurfaceItem *>(); }
    int rows() const { return object_->property("rows").toInt(); }
    int columns() const { return object_->property("columns").toInt(); }
    double valMax() const { return object_->property("maxPower").toDouble(); }
    quint64 receivedCount() const { return object_->property("receivedCount").toULongLong(); }
    quint64 preparedCount() const { return item()->surface().revision; }
    bool latestIsPresented() const
    {
        const auto expected = prepareSurface(raw(), {rows(), columns()},
            object_->property("valLo").toDouble(), object_->property("valHi").toDouble());
        const auto &shown = item()->surface();
        return expected && shown.heights == expected->heights && shown.zMin == expected->zMin
            && shown.zMax == expected->zMax && item()->stats()->revision.load() == shown.revision;
    }
    QVector<double> raw() const
    {
        QVariant value = object_->findChild<QObject *>("surfaceState")->property("raw");
        if (value.metaType() == QMetaType::fromType<QJSValue>()) value = value.value<QJSValue>().toVariant();
        return value.value<QVector<double>>();
    }
    bool setRange(double low, double high)
    {
        QVariant result;
        const bool invoked = QMetaObject::invokeMethod(object_, "setRange", Q_RETURN_ARG(QVariant, result),
            Q_ARG(QVariant, low), Q_ARG(QVariant, high));
        return invoked && result.toBool();
    }
    void updateSpectrum(const QVector<double> &values)
    {
        QElapsedTimer timer;
        timer.start();
        const bool invoked = QMetaObject::invokeMethod(object_, "updateSpectrum", Q_ARG(QVariant, QVariant::fromValue(values)));
        if (!invoked) qFatal("Cannot invoke QML spectrum input.");
        submissionNs_ = timer.nsecsElapsed();
    }
    qint64 lastSubmissionNs() const { return submissionNs_; }
private:
    QObject *const object_;
    qint64 submissionNs_ = 0;
};
