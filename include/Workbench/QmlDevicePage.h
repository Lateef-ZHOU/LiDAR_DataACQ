#pragma once
#include <QPalette>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWidget>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include "Device/DeviceBase/DeviceBase.h"
#include "DockWidget/ChartWidget/QuickChartHost.h" // 借来的图表要按本页调色板推一次主题

// ============================================================
// QmlDevicePage — 一台设备的页面，**内容整页是 QML**（2026-09-21，迁 QML 中）
//
// 与 DevicePage 同职：[ 图表 | 右栏分区 + 日志 ]，区别只在谁来画。本类是过渡期的宿主：
// 它仍是个 QWidget，能原样塞进现在的 QStackedWidget，于是**一台一台地迁**——
// 已迁的设备（sectionUrls 非空）走本页，没迁的还走 DevicePage。
// 外壳（合集栏 + 页面栈）本身迁 QML 是最后一步，那时本类连同 QQuickWidget 一起退场。
//
// **注入四样**：device（分区的 QML 按名读它的属性、调它的槽）、log、sectionUrls、chartItems。
// 用 createWithInitialProperties——QML 那头是 required property，少一样都起不来，
// 拼错名字当场报错而不是静默空白。
//
// **图表是借来的**：归设备值持有，挂进 QML 场景只是换了 parent。本页先于设备析构，而 QML 的
// 父子链会连带删掉子项——那就把设备的图表删了第二次。故析构第一件事是摘出去，由设备自己去删。
// （与 DevicePage 同一条规矩，只是这里要摘两层：QQuickItem 的 parentItem 与 QObject 的 parent。）
// ============================================================
class QmlDevicePage final : public QQuickWidget
{
    Q_OBJECT
public:
    explicit QmlDevicePage(DeviceBase &device, QWidget *parent = nullptr)
        : QQuickWidget(parent), component_(engine(), QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/DevicePage.qml")))
    {
        QSurfaceFormat surface = format();
        surface.setSamples(4); // 自绘曲线的粗线是摊出来的三角形，抗锯齿只能靠多重采样
        setFormat(surface);
        setResizeMode(SizeRootObjectToView);
        setMinimumSize(640, 360); // 根 item 没有隐含尺寸，不给最小值会被布局压成 0 宽、永不渲染

        QVariantList urls;
        for (const QUrl &url : device.sectionUrls())
            urls << url;
        QVariantList charts;
        for (QQuickItem *item : device.chartItems())
        {
            charts << QVariant::fromValue(item);
            borrowed_.append(item);
            QuickChartHost::applyTheme(item, palette()); // QQuickItem 没有 QPalette，主题由宿主推
        }

        auto *root = qobject_cast<QQuickItem *>(component_.createWithInitialProperties(
            {{QStringLiteral("device"), QVariant::fromValue(static_cast<QObject *>(&device))},
             {QStringLiteral("log"), QVariant::fromValue(const_cast<QObject *>(
                                         static_cast<const QObject *>(&device.log())))},
             {QStringLiteral("sectionUrls"), urls},
             {QStringLiteral("chartItems"), charts}}));
        if (!root)
        {
            qWarning("QmlDevicePage: DevicePage.qml 起不来：%s", qPrintable(component_.errorString()));
            return;
        }
        setContent(QUrl(), &component_, root);
        setClearColor(palette().color(QPalette::Window));
    }

    ~QmlDevicePage() override
    {
        for (const auto &chart : borrowed_)
            if (chart)
            {
                chart->setParentItem(nullptr); // 先摘场景图那条链
                chart->setParent(nullptr);     // 再摘对象树那条链——图表归设备删，不随本页死
            }
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QQuickWidget::changeEvent(event);
        if (event->type() != QEvent::PaletteChange)
            return;
        setClearColor(palette().color(QPalette::Window));
        for (const auto &chart : borrowed_)
            if (chart)
                QuickChartHost::applyTheme(chart, palette());
    }

private:
    QQmlComponent component_;                  // 根组件：寿命须长于它造出来的根对象
    QList<QPointer<QQuickItem>> borrowed_;     // 借来的图表（QPointer：设备若先删了它，这里自动变空）
};
