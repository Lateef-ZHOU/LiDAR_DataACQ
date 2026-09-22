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
#include <QVariantMap>
#include "Device/DeviceBase/DeviceBase.h"
#include "DockWidget/ChartWidget/QuickChartItem.h" // 借来的图表要按本页调色板推一次主题

// ============================================================
// QmlHost — **过渡期的宿主**：一页 QML 装进一个 QWidget（2026-09-21 起，迁 QML 中）
//
// 它仍是个 QWidget，能原样塞进现在的 QStackedWidget，于是**一页一页地迁**。
// 外壳（合集栏 + 页面栈）本身迁 QML 是最后一步，那时本类连同 QQuickWidget 一起退场。
//
// 两个构造：
//   · 通用那口 —— 给一个 .qml 的 URL 与一份注入属性（任务页走这条）；
//   · 设备那口 —— 照 DeviceBase 的三口纯虚把四样凑齐（device / log / sectionUrls / chartsQml），
//     转调通用那口。**设备特有的组装只写在这一处。**
// 注入用 createWithInitialProperties——QML 那头是 required property，少一样都起不来，
// 拼错名字当场报错而不是静默空白。
//
// **图表是借来的**：归设备值持有，挂进 QML 场景只是换了 parent。本页先于设备析构，而 QML 的
// 父子链会连带删掉子项——那就把设备的图表删了第二次。故析构第一件事是摘出去，由设备自己去删。
// （要摘两层：QQuickItem 的 parentItem 与 QObject 的 parent。）任务页没有借来的东西，那一列是空的。
// ============================================================
class QmlHost final : public QQuickWidget
{
    Q_OBJECT
public:
    QmlHost(const QUrl &page, const QVariantMap &props, const QList<QQuickItem *> &borrowed = {},
            QWidget *parent = nullptr)
        : QQuickWidget(parent), component_(engine(), page)
    {
        QSurfaceFormat surface = format();
        surface.setSamples(4); // 自绘曲线的粗线是摊出来的三角形，抗锯齿只能靠多重采样
        setFormat(surface);
        setResizeMode(SizeRootObjectToView);
        setMinimumSize(640, 360); // 根 item 没有隐含尺寸，不给最小值会被布局压成 0 宽、永不渲染

        for (QQuickItem *item : borrowed)
        {
            borrowed_.append(item);
            applyChartTheme(item, palette()); // QQuickItem 没有 QPalette，主题由宿主推
        }

        auto *root = qobject_cast<QQuickItem *>(component_.createWithInitialProperties(props));
        if (!root)
        {
            qWarning("QmlHost: %s 起不来：%s", qPrintable(page.toString()), qPrintable(component_.errorString()));
            return;
        }
        setContent(QUrl(), &component_, root);
        setClearColor(palette().color(QPalette::Window));
    }

    // 设备页：把 DeviceBase 的三口纯虚凑成注入的四样。
    explicit QmlHost(DeviceBase &device, QWidget *parent = nullptr)
        : QmlHost(QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/DevicePage.qml")), deviceProps(device),
                  device.chartItems(), parent)
    {
    }

    ~QmlHost() override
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
                applyChartTheme(chart, palette());
    }

private:
    [[nodiscard]] static QVariantMap deviceProps(DeviceBase &device)
    {
        QVariantList urls;
        for (const QUrl &url : device.sectionUrls())
            urls << url;
        return {{QStringLiteral("device"), QVariant::fromValue(static_cast<QObject *>(&device))},
                {QStringLiteral("log"),
                 QVariant::fromValue(const_cast<QObject *>(static_cast<const QObject *>(&device.log())))},
                {QStringLiteral("sectionUrls"), urls},
                {QStringLiteral("chartsQml"), device.chartsQml()}};
    }

    QQmlComponent component_;              // 根组件：寿命须长于它造出来的根对象
    QList<QPointer<QQuickItem>> borrowed_; // 借来的图表（QPointer：设备若先删了它，这里自动变空）
};
