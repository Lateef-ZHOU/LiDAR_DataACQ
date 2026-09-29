// FieldRow —— 一行：左提示词 + 右一个输入框。ParamRow 的"摊平版"对应物。
//
// **和 ParamRow 的区别是方向**：ParamRow 收一个参数对象，由**那个对象**（kind / texts /
// hints / commit）决定这一行画成什么；本件只是个摆放壳，画什么由调用方自己写在里头 ——
// C++ 那侧退回到只提供值与边界。见 qml/ValueField.qml 头注。
//
// 提示词宽度在这里定一次（参数对象不再带 QLabel，摆放回到界面）。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: root
    property alias label: name.text
    property int labelWidth: 120
    // 默认属性：`FieldRow { label: "…"; IntField { … } }` 里那个框直接落进右半边。
    default property alias field: holder.data

    Layout.fillWidth: true
    spacing: 8

    Label {
        id: name
        Layout.preferredWidth: root.labelWidth
        Layout.alignment: Qt.AlignVCenter
        elide: Text.ElideRight
    }
    RowLayout { id: holder; Layout.fillWidth: true; spacing: 6 }
}
