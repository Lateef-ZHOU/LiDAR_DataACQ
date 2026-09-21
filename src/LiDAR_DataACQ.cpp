#include <QApplication>
#include <QFont>
#include <QIcon>
#include <QQuickStyle>
#include <QScreen>
#include "DockWidget/ChartWidget/QuickChartHost.h"
#include "Workbench/WorkbenchWindow.h"

int main(int argc, char *argv[]) {
    // 图表走 Qt Quick 场景图，而 VTK 的渲染器是 OpenGL 的：两者同窗必须先把 Quick 的后端切成 OpenGL，
    // 否则 Quick 侧静默不出图（2026-09-20 实测；详见 QuickChartHost::prepareApplication 的注释）。
    QuickChartHost::prepareApplication();
    // Qt Quick Controls 的样式（迁 QML 用）：FluentWinUI3 贴 Win11 观感，Qt 6.8 起自带。
    // 必须在造出第一个 QML 引擎之前定，故与上一行同处——两条都是"QApplication 之前"的前置条件。
    QQuickStyle::setStyle(QStringLiteral("FluentWinUI3"));
    QApplication app(argc, argv);
    // **中文一律黑体族，别落到宋体去**（2026-09-21 用户）。这一份管 Widgets 与 QML 里的素 Text；
    // Quick Controls 的控件字体另由 qml/qtquickcontrols2.conf 定——它不读这一份，理由见那个文件。
    // 写成家族表而非单个家族：前面的没装就往后找，最后兜到 Qt 的无衬线默认。
    QFont ui;
    ui.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei"),
                    QStringLiteral("SimHei"), QStringLiteral("sans-serif")});
    QApplication::setFont(ui);
    app.setWindowIcon(QIcon("resources/icon/MainWidget.ico"));
    WorkbenchWindow w;
    w.resize(1440, 900);
    w.show();
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    w.move(screen.center() - w.rect().center());
    return QApplication::exec();
}
