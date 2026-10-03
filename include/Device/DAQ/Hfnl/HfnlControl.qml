// HfnlControl —— 国实采集卡的「设备控制」分区：累积时间 + 落盘 + 起停。
//
// **界面不做门控**：「开始采集」起的是一条测试协程，拿不到锁（被任务占着 / 未连接）就当场结束
// 并记一条。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备控制")

    FieldRow {
        label: qsTr("累积时间（s）")
        IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                   minimum: root.device.accumMin; maximum: root.device.accumMax
                   value: root.device.accum
                   onCommitted: function (v) { root.device.accum = v } }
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
