#pragma once
#include "Chart/AngleChartItem.h"
#include "Chart/Wind2DItem.h"
#include "Chart/WindBarbItem.h"
#include <QPointer>
#include <QSignalSpy>
#include <QJSValue>
#include <QQmlComponent>
#include <QtTest/QTest>

inline VerticalWindProfilePtr windProfileFixture(RxTime time, const QVector<double> &heights,
                                                const QVector<double> &speeds, const QVector<double> &directions)
{
    std::vector<WindLayer> layers(static_cast<std::size_t>(heights.size()));
    for (std::size_t i = 0; i < layers.size(); ++i)
        layers[i] = {heights[static_cast<qsizetype>(i)], speeds[static_cast<qsizetype>(i)],
                     directions[static_cast<qsizetype>(i)], 0.0};
    return std::make_shared<const VerticalWindProfileUnit>(time, std::move(layers));
}

// 从设备信号进入真实 QML，观察绘图器公开的轴/悬停结果，不添加生产测试接口。
template<class Check>
void checkChartLayers(QQmlEngine &engine, QQuickWindow &window, SimCardDevice &card,
                      SimGimbalDevice &gimbal, QObject &charts, Check check)
{
    auto *qmlAngle = window.findChild<AngleChartItem *>("configurationAngle");
    auto *qmlBarb = window.findChild<WindBarbItem *>("configurationBarb");
    check("configuration fixtures created through QML", qmlAngle && qmlBarb);
    if (!qmlAngle || !qmlBarb) return;
    AngleChartItem nativeAngle(qmlAngle->configuration());
    WindBarbItem nativeBarb(qmlBarb->configuration());
    nativeAngle.setSize(qmlAngle->size());
    nativeBarb.setSize(qmlBarb->size());
    const RxTime configAt = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())
                            + std::chrono::seconds(10);
    const double configTime = std::chrono::duration<double>(configAt.time_since_epoch()).count();
    for (int k = 0; k < 7; ++k) {
        nativeAngle.append(configAt + std::chrono::seconds(k * 3), k, k, k, k);
        qmlAngle->append(configAt + std::chrono::seconds(k * 3), k, k, k, k);
        const QVector<double> heights{1000.0 - k * 100, 1001.0 - k * 100};
        const auto profile = windProfileFixture(configAt + std::chrono::seconds(k * 3), heights, {10, 10}, {270, 270});
        nativeBarb.appendColumn(profile);
        qmlBarb->appendColumn(profile);
    }
    nativeAngle.applyHover(configTime);
    qmlAngle->applyHover(configTime);
    // ceil(1.1 * 14 / 3) = 6；七次输入仅挤走第一点。
    check("fractional window ratio retains six samples in both creation paths",
        nativeAngle.hover() && qmlAngle->hover()
        && nativeAngle.hover()->at == configTime + 3 && qmlAngle->hover()->at == configTime + 3);
    check("native and QML wind history use the same configuration and bounds",
        nativeBarb.configuration() == qmlBarb->configuration()
        && nativeBarb.xAxis().lo == qmlBarb->xAxis().lo && nativeBarb.xAxis().hi == qmlBarb->xAxis().hi
        && nativeBarb.yAxis().lo == qmlBarb->yAxis().lo && nativeBarb.yAxis().hi == qmlBarb->yAxis().hi);
    check("2D reset remains internal rather than a QML method",
        qmlAngle->metaObject()->indexOfMethod("resetView()") < 0);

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
            Q_EMIT card.profileReady(windProfileFixture(RxTime(std::chrono::duration_cast<RxTime::duration>(
                std::chrono::duration<double>(time + frame))), height, speed, direction));
        }
        check("hidden wind history retains middle as well as newest column", !barb->isVisible()
            && barb->yAxis().hi >= 10000 + card.rows() - 1 && barb->yAxis().lo <= 1000);
    }
    auto *truth = visualItems<WindBarbItem>(root, "truthChart").value(0);
    // 隐藏页尚未布局时不重算轴界；先给它实际尺寸，再从数据界验证首列已存在。
    if (truth) truth->setSize(QSizeF(800, 400));
    check("initial truth snapshot is present in hidden renderer", truth
        && truth->yAxis().hi > card.rows() * card.gateSpacing());

    // 两个生产出口交同一类型，QML 保留精确时间和原始数组份额。
    QSignalSpy truthSignal(&card, &SimCardDevice::truthReady);
    card.publishTruth();
    card.publishTruth();
    const auto truthA = truthSignal.size() > 0 ? truthSignal[0][0].value<VerticalWindProfilePtr>() : nullptr;
    const auto truthB = truthSignal.size() > 1 ? truthSignal[1][0].value<VerticalWindProfilePtr>() : nullptr;
    check("virtual truth republishes the same immutable frame without rebuilding arrays",
        truthA && truthA == truthB && truthA->second.size() == static_cast<std::size_t>(card.rows())
        && truthA->second.front().heightM == RangeGate::rangeOf(0, card.gateSpacing())
        && truthA->second.back().heightM == RangeGate::rangeOf(card.rows() - 1, card.gateSpacing()));
    const RxTime profileAt = configAt + std::chrono::microseconds(123456) + RxTime::duration(1);
    std::vector<WindLayer> layers(static_cast<std::size_t>(card.rows()));
    for (std::size_t i = 0; i < layers.size(); ++i)
        layers[i] = {RangeGate::rangeOf(static_cast<int>(i), card.gateSpacing()), 12.5, 270, -1.25};
    const VerticalWindProfilePtr profile = std::make_shared<const VerticalWindProfileUnit>(profileAt, std::move(layers));
    Q_EMIT card.profileReady(profile);
    auto *profileCapture = window.findChild<QObject *>("arrivalCapture");
    QVariant frameValue = profileCapture ? profileCapture->property("profile") : QVariant{};
    if (frameValue.metaType() == QMetaType::fromType<QJSValue>()) frameValue = frameValue.value<QJSValue>().toVariant();
    const auto throughQml = frameValue.value<VerticalWindProfilePtr>();
    check("QML preserves wind frame identity, RxTime ticks and vertical speed",
        frameValue.metaType() == QMetaType::fromType<VerticalWindProfilePtr>() && throughQml == profile
        && throughQml->first == profileAt && throughQml->second.data() == profile->second.data()
        && throughQml->second.front().vertical == -1.25);
    check("wind renderer only exposes the whole-frame input",
        qmlBarb->metaObject()->indexOfMethod("appendColumn(VerticalWindProfilePtr)") >= 0
        && qmlBarb->metaObject()->indexOfMethod("appendColumn(double,QList<double>,QList<double>,QList<double>)") < 0);
    std::weak_ptr<const VerticalWindProfileUnit> oldest;
    {
        WindBarbItem ringChart(qmlBarb->configuration());
        auto first = windProfileFixture(configAt, {0, 1}, {1, 1}, {0, 0});
        oldest = first;
        ringChart.appendColumn(first);
        first.reset();
        check("wind renderer retains the original immutable frame", !oldest.expired());
        for (int i = 1; i <= 6; ++i)
            ringChart.appendColumn(windProfileFixture(configAt + std::chrono::seconds(i), {0, 1}, {1, 1}, {0, 0}));
        check("wind renderer releases the oldest frame on ring wrap", oldest.expired());
    }

    const auto chart = gimbal.chartTemplate();
    QQmlComponent component(&engine, chart.source);
    auto *angle = qobject_cast<AngleChartItem *>(component.createWithInitialProperties(chart.properties));
    check("QML directly constructs angle renderer", angle != nullptr);
    if (!angle) return;
    angle->setParentItem(window.contentItem());
    angle->setSize(QSizeF(800, 400));
    angle->setVisible(false);
    const RxTime at = configAt + std::chrono::microseconds(123456) + RxTime::duration(1);
    const double time = std::chrono::duration<double>(at.time_since_epoch()).count();
    for (int k = 0; k < 3; ++k)
        Q_EMIT gimbal.anglesReady(at + std::chrono::seconds(k), 10 + k, 20 + k, 30 + k, 40 + k);
    bool retained = true;
    for (int k = 0; k < 3; ++k) {
        angle->applyHover(time + k);
        retained = retained && angle->hover() && angle->hover()->at == time + k
            && angle->hover()->text.contains(QString::number(10 + k, 'f', 2));
    }
    check("hidden angle history retains every device sample", retained);
    auto *capture = window.findChild<QObject *>("arrivalCapture");
    QVariant captured = capture ? capture->property("at") : QVariant{};
    if (captured.metaType() == QMetaType::fromType<QJSValue>())
        captured = captured.value<QJSValue>().toVariant();
    check("QML retains the original RxTime type and exact sub-microsecond ticks",
          captured.metaType() == QMetaType::fromType<RxTime>()
          && captured.value<RxTime>() == at + std::chrono::seconds(2));
    const auto appendMethod = angle->metaObject()->method(angle->metaObject()->indexOfMethod(
        "append(RxTime,double,double,double,double)"));
    check("angle renderer accepts RxTime rather than a numeric time",
          appendMethod.isValid() && appendMethod.parameterMetaType(0) == QMetaType::fromType<RxTime>()
          && angle->metaObject()->indexOfMethod("append(double,double,double,double,double)") == -1);
    QPointer<AngleChartItem> lifetime(angle);
    delete angle;
    Q_EMIT gimbal.anglesReady(at + std::chrono::seconds(3), 13, 23, 33, 43);
    check("QML chart deletion disconnects device safely", lifetime.isNull());
}
