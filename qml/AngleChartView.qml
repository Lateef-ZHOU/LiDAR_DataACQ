// AngleChartView —— 云台角度时间窗图。没有控件条（纵轴固定 0~360°、横轴固定最近 10 分钟），
// 所以这份 QML 就只有一块画布。
//
// 每张图的「绘图区 + 控制区怎么摆」都由图表自己这份 QML 说了算，官邸只负责**实例化**
// （见 GimbalCharts.qml / HfnlCharts.qml）——与右栏那套「官邸自己摆、整块交上去」同一个形制。
import QtQuick
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var chart
    spacing: 0
    ChartHolder { item: root.chart.item }
}
