#include <QFont>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QSurfaceFormat>
#include <QQuickVTKItem.h>

#include "Workbench/Workbench.h"

int main(int argc, char *argv[]) {
    // **必须在 QGuiApplication 之前**（实测）：图表走 Qt Quick 场景图，而 VTK 的渲染器是
    // OpenGL 的；Windows 上 Quick 默认走 Direct3D11，两者同窗时 Quick 侧场景图**整个起不来**
    // ——0 帧、抓帧为空、一块灰板，**不崩溃、不报错、无任何警告**。这一行把后端切成 OpenGL
    // 并调好 surface format（3D 面板本身就是 QQuickVTKItem，直接用它自带的这口）。
    QQuickVTKItem::setGraphicsApi();
    // **自绘曲线的抗锯齿**：那几条粗线是摊成三角形画的（RHI 下 glLineWidth 一律按 1 处理），
    // 只能靠窗口 surface 的多重采样——给**默认** surface format 添一项。
    // **必须在上一行之后**：setGraphicsApi 已把默认格式调成 VTK 要的样子，这里只加不覆盖。
    //（注意别跟 VTK 的 `renderWindow->SetMultiSamples` 搞混：那一口在 QQuickVTKItem 上会让它整块
    // 什么都不画，3D 图的抗锯齿走的是 vtkRenderer::UseFXAAOn。）
    QSurfaceFormat surface = QSurfaceFormat::defaultFormat();
    surface.setSamples(4);
    QSurfaceFormat::setDefaultFormat(surface);
    // Qt Quick Controls 的样式：FluentWinUI3 贴 Win11 观感，Qt 6.8 起自带。
    // 必须在造出第一个 QML 引擎之前定，故与上一行同处——两条都是"QGuiApplication 之前"的前置条件。
    QQuickStyle::setStyle(QStringLiteral("FluentWinUI3"));
    // **QGuiApplication 而不是 QApplication**：本进程没有一个 QWidget，界面整个是 QML。
    // QtWidgets 仍在链接行里，但不是我们要的——它由 VTK 的 GUISupportQt 传递进来
    // （VTK-targets.cmake 里明写着 Qt6::Widgets），我们这边只声明 Qt6::Gui。
    QGuiApplication app(argc, argv);
    // **中文一律黑体族，别落到宋体去**（用户定）。这一份管 QML 里的素 Text；
    // Quick Controls 的控件字体另由 include/Controls/qtquickcontrols2.conf 定——它不读这一份，理由见那个文件。
    // 写成家族表而非单个家族：前面的没装就往后找，最后兜到 Qt 的无衬线默认。
    QFont ui;
    ui.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei"),
                    QStringLiteral("SimHei"), QStringLiteral("sans-serif")});
    QGuiApplication::setFont(ui);
    // 窗口图标不在这儿设：resources/LiDAR_DataACQ.rc 把它以 IDI_ICON1 嵌进 exe，Qt 在 Windows 上注册窗口类时
    // 按这个名字取（资源管理器里 exe 的图标也是它）——图标只有 .rc 这一处事实源。
    // 窗口是 QML 那头的 ApplicationWindow（位置 / 大小 / 标题都在 Workbench.qml 里）。
    Workbench workbench;
    if (!workbench.ready()) // 根窗口没起来（QML 报错已经打在 stderr 上），没什么可跑的
        return -1;
    return QGuiApplication::exec();
}
