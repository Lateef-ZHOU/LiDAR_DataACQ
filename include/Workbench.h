#pragma once
#include <QObject>
#include <QQmlApplicationEngine>
#include <QUrl>

// 启动壳只持有引擎；业务对象全部由各自 QML 官邸拥有。
class Workbench final : public QObject
{
    Q_OBJECT
public:
    explicit Workbench(QObject *parent = nullptr) : QObject(parent)
    {
        engine_.load(QUrl(QStringLiteral("qrc:/qt/qml/Lidar/Workbench.qml")));
    }
    [[nodiscard]] bool ready() const { return !engine_.rootObjects().isEmpty(); }
private:
    QQmlApplicationEngine engine_;
};
