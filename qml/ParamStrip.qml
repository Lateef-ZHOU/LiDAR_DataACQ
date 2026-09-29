// ParamStrip —— 几个参数并排挤成一行，每个一列「上提示词 + 下编辑框」，等宽平分。
// ParamLayout.h 里 controlStrip / paramColumn 的 QML 对应物。
//
// **什么时候用它**：右栏挺宽，而一个角度输入框只需要放得下 "0.00"——一参数一行太浪费。
// 成组的参数（标定三个角、目标位形的两根轴、目标朝向的方位与高度）摆一行更省地方也更像一组。
// 提示词改摆在上方是因为它们通常比框里的数字长（「零位方位角（°）」），左栏塞不下。
//
// 分支不在这儿写：一行一参数与一行几参数**共用 ParamRow 的那套 kind 分支**，这里只换摆法。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

RowLayout {
    id: root
    required property var params // list<参数对象>
    spacing: 12
    Layout.fillWidth: true

    Repeater {
        model: root.params
        delegate: ParamRow {
            required property var modelData
            param: modelData
            labelAbove: true
            Layout.fillWidth: true
            Layout.preferredWidth: 110 // 等宽平分只要求各列**彼此相等**，不要求谎称只要 10 像素——虚报会让上层算出的最小宽度偏小（提示词在上，列宽按它算）
            Layout.alignment: Qt.AlignTop
        }
    }
}
