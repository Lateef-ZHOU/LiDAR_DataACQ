// DirPicker —— 保存目录：一行只读的路径 + 「浏览…」弹系统的选文件夹对话框。
//
// **路径不能手敲**（用户定）：手敲出来的串没法判断是不是一个合法目录——要判就得上正则，还判不全；
// 而对话框里选出来的一定是。故这里只显示，改目录只有「浏览…」这一条路。
// 没有行标签（让出宽度给路径）。路径比栏宽长时从中间省略（盘符与末级目录都留着），鼠标停上去看全文。
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

RowLayout {
    id: root
    required property var device // 目录存在官邸身上（saveDir 属性）
    spacing: 6
    Layout.fillWidth: true

    Label {
        id: path
        Layout.fillWidth: true
        // **钉 preferredWidth**：不钉的话它的 implicitWidth 就是整条路径的文字宽，一条长路径能把所在的
        // 那一栏撑宽（右栏是定宽刚体，见 DevicePage.qml）。钉住之后宽度全由 fillWidth 给，超出的省略。
        Layout.preferredWidth: 1
        // 纯显示量：界面这头没有人会写它，声明式绑定正合适（与输入框的 text 不是一回事）。
        text: root.device.saveDir
        elide: Text.ElideMiddle

        HoverHandler { id: hover }
        // 自家一个 ToolTip 实例，不走附加属性（同 CollectionTab.qml）。只在真被省略时才出。
        ToolTip {
            delay: 400
            timeout: -1
            visible: hover.hovered && path.truncated
            text: path.text
        }
    }
    Button {
        text: qsTr("浏览…")
        onClicked: dialog.open()
    }

    FolderDialog {
        id: dialog
        title: qsTr("选择保存目录")
        currentFolder: "file:///" + root.device.saveDir
        onAccepted: root.device.saveDir = selectedFolder.toString().replace(/^file:\/{3}/, "")
    }
}
