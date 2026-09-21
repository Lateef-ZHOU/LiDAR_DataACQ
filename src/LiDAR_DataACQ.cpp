#include <QApplication>
#include <QFont>
#include <QIcon>
#include <QQuickStyle>
#include <QScreen>
#include <QQuickVTKItem.h>
#include "Workbench/WorkbenchWindow.h"

int main(int argc, char *argv[]) {
    // **必须在 QApplication 之前**（2026-09-20 实测）：图表走 Qt Quick 场景图，而 VTK 的渲染器是
    // OpenGL 的；Windows 上 Quick 默认走 Direct3D11，两者同窗时 Quick 侧场景图**整个起不来**
    // ——0 帧、抓帧为空、一块灰板，**不崩溃、不报错、无任何警告**。这一行把后端切成 OpenGL
    // 并调好 surface format（从前我们手写过一行只切后端的，2026-09-21 起 3D 面板本身就是
    // QQuickVTKItem，直接用它自带的这口，少一份要维护的等价物）。
    QQuickVTKItem::setGraphicsApi();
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
