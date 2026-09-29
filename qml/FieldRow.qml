// FieldRow —— 一行：左提示词 + 右一个输入框。
//
// **它只是个摆放壳**：画什么由调用方自己写在里头，C++ 那侧只提供值与边界。
// 已退役的 ParamRow 是反过来的——收一个参数对象，由**那个对象**（kind / texts / hints /
// commit 一整套 skin 契约）决定这一行画成什么。方向一翻，C++ 就不必再认识控件。
// 见 qml/ValueField.qml 头注。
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
