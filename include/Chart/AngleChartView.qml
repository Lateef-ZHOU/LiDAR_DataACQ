// AngleChartView —— 云台角度图：**一块画布，没有控件条**。
// 纵轴固定 0~360°，横轴是环里实际存着的那段时间；看哪一段归手势（滚轮缩放 / 拖动平移 / 双击复位）。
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
