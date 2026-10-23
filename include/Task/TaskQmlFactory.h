#pragma once
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>
#include "Task/Fixed/FixedTask.h"
#include "Task/Cycle/CycleTask.h"
#include "Task/Snake/SnakeTask.h"

// 任务也由自己的 QML 入口持有，工作台不取得任务的 C++ 实例。
class TaskQmlFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    Q_INVOKABLE QObject *fixed(QObject *owner) const { return make<FixedTask>(owner); }
    Q_INVOKABLE QObject *cycle(QObject *owner) const { return make<CycleTask>(owner); }
    Q_INVOKABLE QObject *snake(QObject *owner) const { return make<SnakeTask>(owner); }
    Q_INVOKABLE QVariantMap describe(QObject *object) const
    {
        auto *task = qobject_cast<TaskBase *>(object);
        if (!task) return {};
        return {{"name", task->displayName()}, {"subtitle", task->subtitle()},
                {"settings", TaskBase::settingsParameters()},
                {"view", task->viewTemplate().toVariantMap()}, {"sections", task->sectionTemplates()}};
    }
private:
    template<class T> static QObject *make(QObject *owner)
    {
        if (!owner) return nullptr;
        auto *task = new T(owner);
        QQmlEngine::setObjectOwnership(task, QQmlEngine::CppOwnership);
        return task;
    }
};
