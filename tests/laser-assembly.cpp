#include <optional>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlListReference>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <LaserUdpDevice.h>
#include <Device.h>
#include <DAQFamily/DAQFrames.h>
#include <QuickChartItem.h>
#include <Wind2DItem.h>
#include <WindBarbItem.h>

constexpr auto cdl5Channels = std::tuple_size_v<Cdl5Channels::element_type>;
constexpr bool fourNativeChannels = cdl5Channels == 4;
static_assert(cdl5Channels == 3 || fourNativeChannels);
constexpr std::array gateWidths{6, 15, 30, 60};

Cdl5Channels sampleChannels(double x)
{
    const auto channel = [x]<class Frame>(int channelIndex) {
        using Range = typename Frame::RowAxisType;
        using Frequency = typename Frame::ColumnAxisType;
        auto spectrum = std::make_unique<Frame>();
        for (std::size_t row = 0; row < Range::count; ++row)
            for (std::size_t bin = 0; bin < Frequency::count; ++bin) {
                const double f = (static_cast<double>(bin) - (42.0 + channelIndex * 15.0)) / 9.0;
                const double r = (static_cast<double>(row) - 200.0) / 100.0;
                (*spectrum)[row * Frequency::count + bin] = 1.0 + (100 + 10 * std::sin(x)) * std::exp(-f*f-r*r);
            }
        std::shared_ptr<const Frame> shared = std::move(spectrum);
        auto radial = RadialWindCalculation::Calc(*shared);
        Cdl5Channel<Range> data;
        data.name = "probe";
        data.spectrum = std::move(shared);
        data.radialWind = std::move(radial.ws);
        data.cnr = std::move(radial.cnr);
        return data;
    };
    return [&]<std::size_t... Slots>(std::index_sequence<Slots...>) {
        return std::make_shared<Cdl5Channels::element_type>(channel.template operator()<
            typename std::remove_cv_t<std::tuple_element_t<Slots, Cdl5Channels::element_type>>::Spectrum>(Slots)...);
    }(std::make_index_sequence<cdl5Channels>{});
}

// 探针按当前源码的信号签名选择图页组，适用于发布固定版和本地热图版。
template<class Device>
constexpr bool hasTimedChannels = requires(Device &device, const Cdl5Channels &channels, RxTime at) {
    device.channelsReady(channels, at, at);
};

template<class Device>
void publishSample(Device &device, const Cdl5Channels &channels, RxTime begin, RxTime end)
{
    if constexpr (hasTimedChannels<Device>)
        Q_EMIT device.channelsReady(channels, begin, end);
    else
        Q_EMIT device.channelsReady(channels);
}

int main(int argc, char **argv)
{
    QQuickWindow::setGraphicsApi(argc > 1 ? QSGRendererInterface::Direct3D11 : QSGRendererInterface::Null);
    QGuiApplication app(argc, argv);
    app.setFont(QFont(QStringLiteral("Microsoft YaHei UI")));
    app.setApplicationVersion(QStringLiteral(LIDAR_VERSION_STRING));
    QQmlApplicationEngine engine;
    QQmlComponent editorCheck(&engine, QUrl::fromLocalFile(QStringLiteral(LIDAR_WORKBENCH_FILE))
        .resolved(QUrl(QStringLiteral("../tests/editor-submit.qml"))));
    std::unique_ptr<QObject> editor(editorCheck.create());
    QVariant passed;
    if (!editor || !QMetaObject::invokeMethod(editor.get(), "verifyBehavior", Q_RETURN_ARG(QVariant, passed))
        || !passed.toBool()) { qCritical() << editorCheck.errors() << "editor submission failed"; return 18; }
    editor.reset();
    engine.load(QUrl::fromLocalFile(QStringLiteral(LIDAR_WORKBENCH_FILE)));
    if (engine.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return 2;
    QQmlListReference devices(window, "devicePages"), tasks(window, "taskPages");
    QQmlListReference gimbals(window, "gimbals"), cards(window, "cards");
    if (devices.count() != 4 || tasks.count() != 3 || gimbals.count() != 1 || cards.count() != 1) return 4;
    if (!window->findChildren<QQuickWindow *>().isEmpty()) return 3;
    const QList<QStringList> expected = {{"McztModule", "Cdl5Module", "Tcm232UdpModule", "LaserUdpModule"}};
    const QList<QQuickWindow *> windows = {window};
    QSet<QObject *> backends;
    for (qsizetype group = 0; group < windows.size(); ++group) {
        QQmlListReference pages(windows[group], "devicePages");
        for (int page = 0; page < pages.count(); ++page) {
            if (pages.at(page)->objectName() != expected[group][page]) return 5;
            auto *state = qvariant_cast<QObject *>(pages.at(page)->property("deviceState"));
            if (!state || !state->property("isOpen").isValid() || state->property("isOpen").toBool() || backends.contains(state)) return 6;
            backends.insert(state);
        }
    }
    auto *laser = qobject_cast<Rayshining::LaserUdpDevice *>(qmlAttachedPropertiesObject<Rayshining::LaserUdpDevice>(devices.at(3)));
    if (!laser || laser->isOpen() || laser->parent() != devices.at(3)) return 6;
    QStringList plotTitles{QStringLiteral("功率谱"), QStringLiteral("径向风")};
    if constexpr (hasTimedChannels<Cdl5Device>)
        plotTitles.append(QStringLiteral("径向风热度图"));
    plotTitles.append(QStringLiteral("风廓线"));
    const int channelCount = static_cast<int>(cdl5Channels);
    const auto chartPageCount = channelCount * plotTitles.size();
    std::array<QuickChartItem *, cdl5Channels> heatmaps{};
    {
        QQmlListReference plots(devices.at(1), "mainPages");
        if (plots.count() != chartPageCount) return 10;
        for (int channel = 0; channel < channelCount; ++channel) {
            const int step = gateWidths[channel];
            const bool mixed = !fourNativeChannels && channel == 1;
            const QString prefix = QStringLiteral("%1m·").arg(step);
            const auto firstPage = channel * plotTitles.size();
            for (qsizetype plot = 0; plot < plotTitles.size(); ++plot)
                if (plots.at(firstPage + plot)->property("title").toString() != prefix + plotTitles[plot]) return 10;
            if constexpr (hasTimedChannels<Cdl5Device>) {
                auto *heatmap = qobject_cast<QuickChartItem *>(
                    plots.at(firstPage + 2)->property("contentItem").value<QObject *>());
                if (!heatmap || heatmap->property("configuration").toMap().value("rangeMask").toInt() != Cdl5MirrorM / step)
                    return 20;
                heatmap->setSize({800, 500});
                heatmaps[channel] = heatmap;
            }
            auto *radial = plots.at(firstPage + 1)->property("contentItem").value<QObject *>();
            if (!radial) return 16;
            for (const auto &name : {"windSpeed", "cnr"}) {
                auto *plot = qobject_cast<Wind2DItem *>(radial->property(QByteArray(name) == "windSpeed" ? "windPlot" : "cnrPlot").value<QObject *>());
                if (!plot) return 16;
                // 混合图的视口直接使用斜距，均匀图沿用门格。查拼接缝两边。
                const int firstGate = Cdl5MirrorM / step;
                for (int gate : {firstGate, 238, 239, mixed ? 240 : 239, mixed ? 419 : 239}) {
                    const double distance = (mixed && gate >= Cdl5::Rows
                        ? Cdl5::Rows * 15 + (gate - Cdl5::Rows) * 60 : gate * step) - Cdl5MirrorM;
                    plot->applyHover(mixed ? distance + 0.5 : gate - firstGate + 0.5);
                    if (!plot->hover() || !plot->hover()->text.contains(QStringLiteral("%1 m").arg(distance, 0, 'f', 0))
                        || !plot->hover()->text.contains("0.000")) return 17;
                }
                plot->clearHover();
            }
        }
    }
    auto *cdlPage = devices.at(1);
    auto *cdl5 = qobject_cast<Cdl5Device *>(qmlAttachedPropertiesObject<Cdl5Device>(cdlPage));
    if (!cdl5 || cdl5->parent() != cdlPage || cards.at(0) != cdl5 || cdl5->isOpen()) return 9;
    for (int t = 0; t < tasks.count(); ++t) {
        QQmlListReference registered(tasks.at(t), "cards"), turns(tasks.at(t), "gimbals");
        if (registered.count() != cards.count() || turns.count() != gimbals.count()) return 11;
        for (int c = 0; c < cards.count(); ++c)
            if (registered.at(c) != cards.at(c)) return 11;
        for (int g = 0; g < gimbals.count(); ++g)
            if (turns.at(g) != gimbals.at(g)) return 11;
    }
    const auto request = std::dynamic_pointer_cast<Cdl5Collector>(cdl5->paramsFor(1));
    if (!dynamic_cast<DAQFamily *>(cdl5) || !request || request->makeSelf()->settled()) return 12;
    for (int channel = 0; channel < channelCount; ++channel) {
        auto *radial = cdlPage->findChild<QObject *>(QString("radialADC%1").arg(channel));
        auto *barbs = cdlPage->findChild<WindBarbChart *>(QString("barbsADC%1").arg(channel));
        if (!radial || !barbs || !qobject_cast<Wind2DItem *>(radial->property("windPlot").value<QObject *>())
            || !qobject_cast<Wind2DItem *>(radial->property("cnrPlot").value<QObject *>())) return 13;
    }
    const auto sampleFrames = sampleChannels(0);
    const auto sampleEnd = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    publishSample(*cdl5, sampleFrames, sampleEnd - std::chrono::seconds(1), sampleEnd);
    if constexpr (hasTimedChannels<Cdl5Device>) {
        const double end = std::chrono::duration<double>(sampleEnd.time_since_epoch()).count();
        constexpr std::array gateEnds{960.0, fourNativeChannels ? 3120.0 : 13920.0, 6720.0, 13920.0};
        for (std::size_t i = 0; i < heatmaps.size(); ++i) {
            const auto &heatmap = *heatmaps[i];
            if (heatmap.xAxis().lo != end - 1.0 || heatmap.xAxis().hi != end
                || heatmap.yAxis().lo != 0.0 || heatmap.yAxis().hi != gateEnds[i])
                return 21;
        }
    }
    const auto hoverMatches = [&]<std::size_t Slot>() {
        const auto &channel = std::get<Slot>(*sampleFrames);
        using Spectrum = typename std::remove_cvref_t<decltype(channel)>::Spectrum;
        QObject *const view = cdlPage->findChild<QObject *>(QString("radialADC%1").arg(static_cast<int>(Slot)));
        constexpr bool mixed = !fourNativeChannels && Slot == 2;
        const int firstGate = static_cast<int>(Cdl5MirrorM / Spectrum::rowAxis.at(1));
        const int lastGate = static_cast<int>(Spectrum::rowAxis.count) - 1;
        for (const auto *role : {"windPlot", "cnrPlot"}) {
            auto *plot = qobject_cast<Wind2DItem *>(view->property(role).value<QObject *>());
            const bool wind = QByteArray(role) == "windPlot";
            for (int gate : {firstGate, Cdl5::Rows - 1, mixed ? Cdl5::Rows : lastGate, lastGate}) {
                const auto distance = Spectrum::rowAxis.at(gate) - Cdl5MirrorM;
                const double value = wind ? (*channel.radialWind)[gate] : (*channel.cnr)[gate];
                plot->applyHover(mixed ? distance + 0.5 : gate - firstGate + 0.5);
                if (!plot->hover() || !plot->hover()->text.contains(QStringLiteral("%1 m").arg(distance, 0, 'f', 0))
                    || !plot->hover()->text.endsWith(QString::number(value, 'f', 3))) return false;
            }
            plot->clearHover();
        }
        return true;
    };
    const bool allHover = [&]<std::size_t... Slots>(std::index_sequence<Slots...>) {
        return (hoverMatches.template operator()<Slots>() && ...);
    }(std::make_index_sequence<cdl5Channels>{});
    if (!allHover) return 19;
    Cdl5Profiles profiles;
    std::apply([](auto &...column) {
        ((column.profile = [] {
            using Frame = std::remove_const_t<typename decltype(column.profile)::element_type>;
            auto frame = std::make_shared<Frame>(std::chrono::system_clock::now(), 30.0);
            frame->fill(LinAlg::ColumnVector<3>{3, 4, 1});
            return frame;
        }()), ...);
    }, profiles);
    Q_EMIT cdl5->profilesReady(profiles);
    engine.collectGarbage();
    if (!std::apply([](const auto &...column) { return ((column.profile.use_count() == 2) && ...); }, profiles)) return 15;
    // 每张风廓线图只在历史中持有自己的通道帧。

    for (auto *view : windows) { view->setWidth(1440); view->setHeight(900); }
    QTimer pages;
    int pageIndex = 0;
    QObject::connect(&pages, &QTimer::timeout, &app, [&] {
        for (auto *view : windows) {
            const auto count = QQmlListReference(view, "pages").count();
            view->setProperty("currentPage", pageIndex % count);
        }
        ++pageIndex;
        if (argc > 1 && pageIndex == 3)
            QTimer::singleShot(300, &app, [&] {
                if (!window->grabWindow().save(QString::fromLocal8Bit(argv[1]) + "-tcm232.png")) app.exit(7);
            });
    });
    pages.start(800);
    QTimer sample;
    constexpr std::chrono::milliseconds samplePeriod{100};
    int i = 0;
    QObject::connect(&sample, &QTimer::timeout, &app, [&] {
        const double x = ++i * 0.15;
        Q_EMIT laser->telemetryReady(std::chrono::system_clock::now(), Rayshining::Module::Seed,
            {{"laserTemperature", 30 + std::sin(x)}, {"mcuTemperature", 40 + std::cos(x)},
             {"pa1Current", 3 + std::sin(x) * 0.2}, {"pa2Current", 2 + std::cos(x) * 0.3},
             {"pa3Current", 1 + std::sin(x) * 0.3}, {"sdCurrent", 0.03 + std::sin(x) * 0.005},
             {"voltage", 24 + std::cos(x) * 0.1}, {"pztOffset", 2 + std::cos(x) * 0.1}});
        const auto end = sampleEnd + i * samplePeriod;
        publishSample(*cdl5, sampleChannels(x), end - samplePeriod, end);
    });
    if (argc > 1) sample.start(samplePeriod); // 演示数据仅用于截图，不进入生产程序。
    QTimer::singleShot(8000, &app, [&] {
        if (argc > 1) {
            for (auto *view : windows) {
                if (!view->grabWindow().save(QString::fromLocal8Bit(argv[1]) + "-" + view->objectName() + ".png")) {
                    app.exit(7); return;
                }
            }
        }
        for (const auto *state : backends)
            if (state->property("isOpen").toBool()) { app.exit(8); return; }
        std::cout << "4 devices, 3 tasks, " << chartPageCount << " flat chart pages, "
                  << (fourNativeChannels ? "four native channels" : "mixed 15 m channel");
        if constexpr (hasTimedChannels<Cdl5Device>)
            std::cout << ", " << channelCount << " radial wind heatmaps with shared time bounds";
        std::cout << " and 8 second smoke passed\n";
        app.quit();
    });
    return app.exec();
}
