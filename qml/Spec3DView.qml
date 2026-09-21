// Spec3DView —— 3D 功率谱：上面一块 VTK 画布，下面一条控件条（距离门 / 频率值 / 功率谱范围 / 颜色图）。
//
// 两件只有这份 QML 能做的事：
//   · **主题**：QQuickItem 没有 QPalette，底色与前景得由这一层推给它（VTK 那边要连 alpha 一起设，
//     见 VTK3DBase.h 的 Spec3DItem 类注）。
//   · **可见性**：页面没显示时整个场景不渲染，C++ 那头看不出来（QQuickItem::isVisible 说的是
//     另一回事），所以由这里把"看得见了没"告诉它，好让它补推最近一帧。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var chart
    spacing: 4

    ChartHolder { item: root.chart.item }

    ParamStrip { params: [root.chart.row, root.chart.col, root.chart.val, root.chart.colorMap] }

    Component.onCompleted: {
        root.chart.applyTheme(palette.windowText, palette.base)
        root.chart.setVisibleToUser(root.visible)
    }
    onVisibleChanged: root.chart.setVisibleToUser(root.visible)
    Connections {
        target: root.palette
        function onChanged() { root.chart.applyTheme(root.palette.windowText, root.palette.base) }
    }
}
