#pragma once
#include <concepts>
#include <type_traits>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>
#include "Task/Fixed/FixedTask.h"
#include "Task/Cycle/CycleTask.h"
#include "Task/Snake/SnakeTask.h"

// 工厂只创建精确类型的 final 后端，所有权归 QML 官邸；不参与页面装配。
class TaskQmlFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    Q_INVOKABLE FixedTask *fixed(QObject *owner) const { return make<FixedTask>(owner); }
    Q_INVOKABLE CycleTask *cycle(QObject *owner) const { return make<CycleTask>(owner); }
    Q_INVOKABLE SnakeTask *snake(QObject *owner) const { return make<SnakeTask>(owner); }
private:
    template<class T> requires std::derived_from<T, TaskBase> && std::is_final_v<T>
    static T *make(QObject *owner)
    {
        if (!owner) return nullptr;
        auto *task = new T(owner);
        QQmlEngine::setObjectOwnership(task, QQmlEngine::CppOwnership);
        return task;
    }
};
