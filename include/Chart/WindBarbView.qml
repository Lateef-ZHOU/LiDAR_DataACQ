// WindBarbView —— 风羽图：**一块画布，没有控件条**。
//
// 密度由绘图区像素现推，看哪一段归手势（滚轮缩放 / 拖动平移 / 双击复位）——没有什么要用旋钮调的。
// 本件只有一行，留着是为了 HfnlCharts / LidarQCharts 按「每张图一份 View」的同一个形制引用，
// 将来真要在图下面挂东西时也有个落点。
import QtQuick
import QtQuick.Layouts
import Lidar

ChartHolder {
    required property var chart
    item: chart.item
}
