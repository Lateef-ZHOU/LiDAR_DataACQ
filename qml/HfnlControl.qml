// HfnlControl —— 国实采集卡的「设备控制」分区：积分时长 + 落盘 + 起停。
//
// **动作一律直发**：验锁在 Device::send / TryLock 里做，被任务占着就拒并记一条；界面不做门控。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("设备控制")

    FieldRow {
        label: qsTr("累积时长（s）")
        IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                   minimum: root.device.durationMin; maximum: root.device.durationMax
                   value: root.device.duration
                   onCommitted: function (v) { root.device.duration = v } }
    }
    BoolField { text: qsTr("保存数据"); value: root.device.save
                onCommitted: function (v) { root.device.save = v } }
    DirPicker { device: root.device }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("开始采集"); onClicked: root.device.onTestStart() }
        Button { Layout.fillWidth: true; text: qsTr("停止采集"); onClicked: root.device.onTestStop() }
    }
}
