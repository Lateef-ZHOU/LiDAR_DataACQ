#pragma once
#include <QUrl>
#include <QVariantMap>

// 官邸内部的业务模板：组件地址与创建参数。QmlTemplate.js 封装为创建动作再交给顶层。
// properties 中的 QObject 指针只借用所属官邸的业务对象，不作为顶层装配数据公开。
struct QmlTemplate
{
    QUrl source;
    QVariantMap properties;

    [[nodiscard]] QVariantMap toVariantMap() const
    {
        return {{QStringLiteral("source"), source}, {QStringLiteral("properties"), properties}};
    }
};
