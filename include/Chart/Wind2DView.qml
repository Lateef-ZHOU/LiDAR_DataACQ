// Wind2DView —— 风速 | CNR 剖面：**一块画布（内含并排两块面板），没有控件条**。
//
// 看哪一段归手势（滚轮缩放 + 拖动平移 + 双击复位）；再设区间旋钮就要维护「旋钮 ↔ 视口」两份账。
// 3D 功率谱的数值控件控制高度钳值，与这里的手势视口独立。
// 本件只有一行，留着的理由同 WindBarbView。
import QtQuick

ChartHolder {
    required property var chart
    item: chart.item
}
