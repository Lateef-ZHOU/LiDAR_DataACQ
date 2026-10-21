// 任务族业务分区：保存开关与本机目录，值与校验归 TaskBase。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var task
    title: qsTr("落盘")

    BoolField { text: qsTr("保存数据到本地"); value: root.task.save
                onCommitted: function (v) { root.task.save = v } }
    PathField { title: qsTr("选择保存目录")
                value: root.task.saveDir; text: root.task.saveDirText
                onCommitted: function (dir) { root.task.saveDir = dir } }

    Label {
        Layout.fillWidth: true
        text: qsTr("会话目录下还会按设备标识再分一层，多台设备同时采集不撞名。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        color: palette.placeholderText
    }
}
