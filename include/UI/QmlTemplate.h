#pragma once
#include <QUrl>
#include <QVariantMap>

// 页面创建描述：业务所有者提供组件地址和初始参数，装配层原样交给 Loader。
// properties 中的 QObject 指针只借用；业务对象必须比创建出的页面长寿。
struct QmlTemplate
{
    QUrl source;
    QVariantMap properties;

    [[nodiscard]] QVariantMap toVariantMap() const
    {
        return {{QStringLiteral("source"), source}, {QStringLiteral("properties"), properties}};
    }
};
