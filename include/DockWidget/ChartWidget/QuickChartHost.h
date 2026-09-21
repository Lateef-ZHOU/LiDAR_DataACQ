#pragma once
#include <QColor>
#include <QEvent>
#include <QPalette>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSurfaceFormat>
#include <QUrl>
#include <QWidget>

#include "QuickChartItem.h"

// ============================================================
// QuickChartHost —— 把一个自绘 QQuickItem 装进 QWidget 界面的宿主
//
// **IS-A QQuickWidget**（本身就是 QWidget）：于是 `DeviceBase::charts()` 交 `QList<QWidget *>` 那条口不用改，
// 设备页也照旧摆——**绘图上 Qt Quick 这一步，UI 一个字不用动**。
//
// **不需要任何 .qml / .qrc 文件**（2026-09-20 实测）：`setContent(QUrl(), nullptr, item)` 直接把 C++ 造的
// item 当根。将来外壳整体迁 QML 时，同一个 item 原样挂进 QML 场景，不返工。
//
// **必须先切 OpenGL 后端**：见 prepareApplication()。
//
// 主题：QQuickItem 没有调色板，故本宿主监听 PaletteChange，把 Base / WindowText / 两者混出的网格色推给 item，
// 并同步 QQuickWidget 的清屏色（背景不由 item 画）。
// ============================================================
class QuickChartHost : public QQuickWidget
{
    Q_OBJECT
public:
    // [主] **必须在 QApplication 之前调**（2026-09-20 实测，见记忆 project-qml-migration）：
    // Windows 上 Qt Quick 默认走 Direct3D11，而 VTK 的渲染器是 OpenGL 的；两者同窗时 Quick 侧场景图
    // **整个起不来**——0 帧、抓帧为空、一块灰板，**不崩溃、不报错、无任何警告**。只有切后端管用。
    // （VTK 自己的 QQuickVTKItem::setGraphicsApi() 干的就是同一件事；我们没链那个模块，故手写一行。）
    // 代价：放弃 D3D11。只要 VTK 还在，这个开关就钉死。
    static void prepareApplication() { QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL); }

    // item 交出即归本宿主（QQuickWidget 接管根对象的寿命）。根可以是一张图，也可以是装着几张图的容器。
    explicit QuickChartHost(QQuickItem *item, QWidget *parent = nullptr) : QQuickWidget(parent), item_(item)
    {
        QSurfaceFormat surface = format();
        surface.setSamples(4); // 多重采样：粗曲线是自己摊的三角形，抗锯齿只能靠它
        setFormat(surface);
        setResizeMode(SizeRootObjectToView);
        // 根 item 没有隐含尺寸 → sizeHint 为 0 → 会被 QSplitter / 布局压成 0 宽，item 宽度算成负数、永不渲染。
        // （2026-09-20 探针里栽过一次。）
        setMinimumSize(320, 200);
        setContent(QUrl(), nullptr, item_);
        applyTheme();
    }

    // [主] **借出图表 item**（2026-09-21，迁 QML 中）：QML 页把它挂进自己的场景，本宿主随之空着不显示。
    // 只是换了 parent——item 仍归本宿主删，QML 页析构前要摘还（见 QmlDevicePage）。
    [[nodiscard]] QQuickItem *chartItem() const { return item_; }

    // [主] 按一份调色板给整棵图表子树推主题。QQuickItem 没有 QPalette，QML 页也没有 QWidget 的
    // changeEvent，故开成静态口，两种宿主共用同一套配色算法。
    static void applyTheme(QQuickItem *item, const QPalette &pal)
    {
        const QColor bg = pal.color(QPalette::Base);
        const QColor fg = pal.color(QPalette::WindowText);
        const QColor grid(qRound(bg.red() * 0.72 + fg.red() * 0.28), qRound(bg.green() * 0.72 + fg.green() * 0.28),
                          qRound(bg.blue() * 0.72 + fg.blue() * 0.28));
        themeTree(item, bg, fg, grid);
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QQuickWidget::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
            applyTheme();
    }

    [[nodiscard]] QQuickItem *item() const { return item_; }

private:
    void applyTheme()
    {
        setClearColor(palette().color(QPalette::Base));
        applyTheme(item_, palette());
    }

    // 根底下可能不止一张图（并排的两块），逐个推——不是 QuickChartItem 的节点跳过，继续往下找。
    static void themeTree(QQuickItem *node, const QColor &bg, const QColor &fg, const QColor &grid)
    {
        if (!node)
            return;
        if (auto *chart = qobject_cast<QuickChartItem *>(node))
            chart->setColors(bg, fg, grid);
        for (auto *child : node->childItems())
            themeTree(child, bg, fg, grid);
    }

    QQuickItem *item_; // 根对象，归 QQuickWidget
};
