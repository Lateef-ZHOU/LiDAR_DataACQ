#pragma once
#include "Chart/AngleChartItem.h"
#include "Chart/Wind2DItem.h"
#include "Chart/WindBarbItem.h"
#include <QPointer>
#include <QSignalSpy>
#include <QQmlComponent>
#include <QtTest/QTest>

// 从设备信号进入真实 QML，观察绘图器公开的轴/悬停结果，不添加生产测试接口。
template<class Check>
void checkChartLayers(QQmlEngine &engine, QQuickWindow &window, SimCardDevice &card,
                      SimGimbalDevice &gimbal, QObject &charts, Check check)
{
    auto *root = qobject_cast<QQuickItem *>(&charts);
    auto *wind = visualItems<Wind2DItem>(root, "windSpeed").value(0);
    auto *cnr = visualItems<Wind2DItem>(root, "cnr").value(0);
    check("QML owns both 2D renderers", wind && cnr);
    if (!wind || !cnr) return;
    Q_EMIT card.wsReady(QVector<double>(card.rows(), 12.25));
    Q_EMIT card.cnrReady(QVector<double>(card.rows(), -3.5));
    cnr->applyHover(2.5);
    wind->applyHover(2.5);
    check("hidden profiles receive data without a controller cache", !wind->isVisible()
        && wind->hover() && wind->hover()->text.contains("12.25")
        && cnr->hover() && cnr->hover()->text.contains("-3.50"));
    QSignalSpy hoverEcho(cnr, &QuickChartItem::hoverMoved);
    Q_EMIT wind->hoverMoved(8.5);
    check("QML hover linkage consumes without echo", cnr->hover() && cnr->hover()->at == 8.5 && hoverEcho.isEmpty());
    Q_EMIT wind->hoverEnded();
    check("QML hover exit clears peer", !cnr->hover());
    QSignalSpy viewEcho(cnr, &QuickChartItem::yViewChanged);
    Q_EMIT wind->yViewChanged(10, 30, false);
    check("QML vertical range linkage consumes without echo", cnr->yAxis().lo == 10
        && cnr->yAxis().hi == 30 && !cnr->yAxis().follow && viewEcho.isEmpty());
    Q_EMIT wind->yViewChanged(0, card.rows(), true);

    WindBarbItem *barb = nullptr;
    for (auto *candidate : visualItems<WindBarbItem>(root))
        if (candidate->objectName() != "truthChart") barb = candidate;
    check("QML owns wind history renderer", barb != nullptr);
    if (barb) {
        const double time = QDateTime::currentMSecsSinceEpoch() / 1000.0 + 10;
        QVector<double> height(card.rows()), speed(card.rows(), 10), direction(card.rows(), 270);
        for (int frame = 0; frame < 3; ++frame) {
            for (int k = 0; k < card.rows(); ++k) height[k] = (frame == 1 ? 10000 : 1000) + k;
            Q_EMIT card.profileReady(time + frame, height, speed, direction);
        }
        check("hidden wind history retains middle as well as newest column", !barb->isVisible()
            && barb->yAxis().hi >= 10000 + card.rows() - 1 && barb->yAxis().lo <= 1000);
    }
    auto *truth = visualItems<WindBarbItem>(root, "truthChart").value(0);
    // 隐藏页尚未布局时不重算轴界；先给它实际尺寸，再从数据界验证首列已存在。
    if (truth) truth->setSize(QSizeF(800, 400));
    check("initial truth snapshot is present in hidden renderer", truth
        && truth->yAxis().hi > card.rows() * card.gateSpacing());

    QQmlComponent component(&engine, gimbal.chartsQml());
    auto *angle = qobject_cast<AngleChartItem *>(component.createWithInitialProperties({{"device", QVariant::fromValue(&gimbal)}}));
    check("QML directly constructs angle renderer", angle != nullptr);
    if (!angle) return;
    angle->setParentItem(window.contentItem());
    angle->setSize(QSizeF(800, 400));
    angle->setVisible(false);
    const double time = QDateTime::currentMSecsSinceEpoch() / 1000.0 + 10;
    for (int k = 0; k < 3; ++k) Q_EMIT gimbal.anglesReady(time + k, 10 + k, 20 + k, 30 + k, 40 + k);
    bool retained = true;
    for (int k = 0; k < 3; ++k) {
        angle->applyHover(time + k);
        retained = retained && angle->hover() && angle->hover()->at == time + k
            && angle->hover()->text.contains(QString::number(10 + k, 'f', 2));
    }
    check("hidden angle history retains every device sample", retained);
    QPointer<AngleChartItem> lifetime(angle);
    delete angle;
    Q_EMIT gimbal.anglesReady(time + 3, 13, 23, 33, 43);
    check("QML chart deletion disconnects device safely", lifetime.isNull());
}
