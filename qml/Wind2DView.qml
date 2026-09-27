// Wind2DView —— 风速 | CNR 剖面：**一块画布（内含并排两块面板），没有控件条**。
//
// 三个区间旋钮（距离 / 风速 / CNR）已于 2026-09-27 删除：滚轮缩放 + 拖动平移 + 双击复位
// 是它们的绝对上位替代，留着反而要维护「旋钮 ↔ 视口」两份账的同步。
// 本件因此只剩一行，留着的理由同 BarbView：HfnlCharts / LidarQCharts 那三处引用不必各自改写，
// 将来真要在图下面挂东西时也有个落点。
//
// （3D 功率谱的控件条**不删**：它那几个旋钮不是视图范围，是「取哪一行、哪一列」——鼠标替代不了。）
import QtQuick
import QtQuick.Layouts
import Lidar

ChartHolder {
    required property var chart
    item: chart.item
}
