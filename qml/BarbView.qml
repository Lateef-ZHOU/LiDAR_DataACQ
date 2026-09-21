// BarbView —— 风羽图：上面一块画布，下面一条控件条（时间窗 / 高度范围 / 最多风羽）。
import QtQuick
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var chart
    spacing: 4

    ChartHolder { item: root.chart.item }
    ParamStrip { params: [root.chart.timeWindow, root.chart.height, root.chart.maxBarbs] }
}
