// BarbView —— 风羽图：上面一块画布，下面一条控件条（时间窗 / 高度范围）。
// **「最多风羽」已于 2026-09-23 删除**：密度改由绘图区像素现推，不再是人填的量（见 WindBarbChart.h）。
import QtQuick
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var chart
    spacing: 4

    ChartHolder { item: root.chart.item }
    ParamStrip { params: [root.chart.timeWindow, root.chart.height] }
}
