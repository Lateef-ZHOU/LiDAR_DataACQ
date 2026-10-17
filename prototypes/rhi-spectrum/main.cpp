#include "Chart/Surface/SurfaceChart.h"
#include "DemoSource.h"
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <limits>

int runSelfTest(QQuickWindow *window, const QString &outputDirectory);

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({QStringLiteral("grid"), QStringLiteral("距离门数 x 频点数"), QStringLiteral("rowsxcolumns"), QStringLiteral("450x200")});
    parser.addOption({QStringLiteral("self-test"), QStringLiteral("运行窗口自检并保存证据"), QStringLiteral("directory")});
    parser.process(app);
    const auto dimensions = parser.value(QStringLiteral("grid")).split('x');
    const SurfaceGrid grid{dimensions.value(0).toInt(), dimensions.value(1).toInt()};
    if (dimensions.size() != 2 || grid.rows < 2 || grid.columns < 2
        || static_cast<qint64>(grid.rows) * grid.columns > std::numeric_limits<int>::max() / 6) {
        qCritical("Invalid grid size; use --grid rowsxcolumns with dimensions >= 2.");
        return 2;
    }
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    // 规格在实例化时传入；QML 只展示该实例，不持有第二份行列配置。
    SurfaceChart controller(grid.rows, grid.columns, 1.0e13);
    controller.setRange(0, 220);
    DemoSource demo(grid);
    QObject::connect(&demo, &DemoSource::frameReady, &controller, &SurfaceChart::updateSpectrum);
    demo.generateFrame();
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("control"), QVariant::fromValue(&controller)}, {QStringLiteral("demo"), QVariant::fromValue(&demo)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
    engine.loadFromModule("RhiPrototype", "Main");
    if (engine.rootObjects().isEmpty())
        return 2;
    if (parser.isSet(QStringLiteral("self-test"))) {
        const QString outputDirectory = parser.value(QStringLiteral("self-test"));
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        window->hide(); // 测试启动器隐藏控制台时，Windows 会覆盖首次 ShowWindow。
        window->show();
        QTimer::singleShot(0, &app, [window, &app, outputDirectory] {
            app.exit(runSelfTest(window, outputDirectory));
        });
    }
    const int result = app.exec();
    // C++ 独持 Item；先摘还，再由 engine 拆 QML 树。
    controller.item()->setParentItem(nullptr);
    controller.item()->setParent(nullptr);
    return result;
}
