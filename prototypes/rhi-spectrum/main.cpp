#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

int runSelfTest(QQuickWindow *window, const QString &outputDirectory);

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
    engine.loadFromModule("RhiPrototype", "Main");
    if (engine.rootObjects().isEmpty())
        return 2;
    const QStringList arguments = app.arguments();
    const int testArgument = arguments.indexOf(QStringLiteral("--self-test"));
    if (testArgument >= 0) {
        if (testArgument + 1 >= arguments.size())
            return 2;
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        window->hide(); // 测试启动器隐藏控制台时，Windows 会覆盖首次 ShowWindow。
        window->show();
        QTimer::singleShot(0, &app, [window, &app, arguments, testArgument] {
            app.exit(runSelfTest(window, arguments.at(testArgument + 1)));
        });
    }
    return app.exec();
}
