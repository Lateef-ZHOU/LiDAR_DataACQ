// DirPicker —— 保存目录：路径框 + 「浏览…」弹系统的选文件夹对话框。
// DirectoryPicker.h（Widgets 版）的 QML 对应物。
//
// 没有行标签（让出宽度给路径），靠占位字说明这是什么。路径框也能直接手改；
// 取值时原样交出，不存在的目录由落盘那一侧 mkpath。
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

RowLayout {
    id: root
    required property var device // 目录存在官邸身上（saveDir 属性）
    spacing: 6
    Layout.fillWidth: true

    TextField {
        id: field
        Layout.fillWidth: true
        placeholderText: qsTr("保存目录")
        text: root.device.saveDir
        onEditingFinished: root.device.saveDir = text
        Connections {
            target: root.device
            function onSaveDirChanged() { if (!field.activeFocus) field.text = root.device.saveDir }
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
