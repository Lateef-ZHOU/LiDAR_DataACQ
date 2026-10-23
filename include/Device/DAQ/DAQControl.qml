// 采集卡族公共控制；型号只补充内容和是否需要单独下发累积时间。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var device
    property bool sendParameters: false
    property string accumulationHint: ""
    default property alias modelContent: modelFields.data
    title: qsTr("设备控制")

    ColumnLayout { id: modelFields; Layout.fillWidth: true; spacing: 8 }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        FieldRow {
            Layout.fillWidth: true
            label: qsTr("累积时间（s）")
            IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                       minimum: root.device.accumMin; maximum: root.device.accumMax
                       value: root.device.accum
                       onCommitted: function (v) { root.device.accum = v } }
        }
        Button { visible: root.sendParameters; text: qsTr("下发"); onClicked: root.device.onSendParams() }
    }
    Label {
        visible: text.length > 0
        text: root.accumulationHint
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        Layout.fillWidth: true
    }
    BoolField { text: qsTr("保存数据"); value: root.device.save
                onCommitted: function (v) { root.device.save = v } }
    PathField { title: qsTr("选择保存目录")
                value: root.device.saveDir; text: root.device.saveDirText
                onCommitted: function (dir) { root.device.saveDir = dir } }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("开始采集"); onClicked: root.device.onTestStart() }
        Button { Layout.fillWidth: true; text: qsTr("停止采集"); onClicked: root.device.onTestStop() }
    }
}
