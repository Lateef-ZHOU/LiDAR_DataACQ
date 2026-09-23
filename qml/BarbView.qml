// BarbView —— 风羽图：**一块画布，没有控件条**。
//
// 三个旋钮（最多风羽 / 时间窗 / 高度范围）已于 2026-09-23~24 全部删除：
// 密度由绘图区像素现推，视图范围归手势（滚轮缩放 / 拖动平移 / 双击复位）。
// 本件因此只剩一行，留着是为了 HfnlCharts / LidarQCharts 那三处引用不必各自改写，
// 也为了将来真要在图下面挂东西时有个落点。
import QtQuick
import QtQuick.Layouts
import Lidar

ChartHolder {
    required property var chart
    item: chart.item
}
