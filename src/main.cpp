#include <cstdlib>
#include <QFont>
#include <QGuiApplication>
#include <QSurfaceFormat>
#include <QQuickWindow>

#include "UI/Workbench/Workbench.h"

int main(int argc, char *argv[]) {
    // 图表统一走 Direct3D11（用户定）；在第一只窗口及场景图创建前确定后端。
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    // 窗口 4x MSAA 保持自绘 2D 几何边缘平滑；Surface 自己的离屏目标使用固定 SSAA。
    QSurfaceFormat surface = QSurfaceFormat::defaultFormat();
    surface.setSamples(4);
    QSurfaceFormat::setDefaultFormat(surface);
    // 界面全是 QML，没有 QWidget。
    QGuiApplication app(argc, argv);
    // 版本号只有 CMake 的 project(VERSION) 一处：经编译定义进来，窗口标题（Workbench.qml）按 Qt.application.version 读。
    QGuiApplication::setApplicationVersion(QStringLiteral(LIDAR_VERSION_STRING));
    // **中文一律黑体族，别落到宋体去**（用户定）。这一份管 QML 里的素 Text；
    // Quick Controls 的控件字体另由 include/UI/Controls/qtquickcontrols2.conf 定——它不读这一份，理由见那个文件。
    // 家族名与那个文件写同一个（Win10 起自带），不另列后备表。
    QGuiApplication::setFont(QFont(QStringLiteral("Microsoft YaHei UI")));
    // 窗口图标不在这儿设：同夹的 LiDAR_DataACQ.rc 把它以 IDI_ICON1 嵌进 exe，Qt 在 Windows 上注册窗口类时
    // 按这个名字取（资源管理器里 exe 的图标也是它）——图标只有 .rc 这一处事实源。
    // 窗口是 QML 那头的 ApplicationWindow（位置 / 大小 / 标题都在 Workbench.qml 里）。
    Workbench workbench;
    if (!workbench.ready()) // 根窗口没起来（QML 报错已经打在 stderr 上），没什么可跑的
        return EXIT_FAILURE;
    return QGuiApplication::exec();
}
