// Wind2DView —— 风速 | CNR 剖面：上面并排两块面板（共用高度轴、悬停联动），下面一条控件条。
import QtQuick
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var chart
    spacing: 4

    ChartHolder { item: root.chart.item }
    ParamStrip { params: [root.chart.dist, root.chart.ws, root.chart.cnr] }
}
