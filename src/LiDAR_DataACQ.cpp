#include <QApplication>
#include <QIcon>
#include <QScreen>
#include "DockWidget/ChartWidget/QuickChartHost.h"
#include "Workbench/WorkbenchWindow.h"

int main(int argc, char *argv[]) {
    // 图表走 Qt Quick 场景图，而 VTK 的渲染器是 OpenGL 的：两者同窗必须先把 Quick 的后端切成 OpenGL，
    // 否则 Quick 侧静默不出图（2026-09-20 实测；详见 QuickChartHost::prepareApplication 的注释）。
    QuickChartHost::prepareApplication();
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon("resources/icon/MainWidget.ico"));
    WorkbenchWindow w;
    w.resize(1440, 900);
    w.show();
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    w.move(screen.center() - w.rect().center());
    return QApplication::exec();
}
