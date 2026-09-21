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

    ParamRow { param: root.device.duration }
    ParamRow { param: root.device.save }
    DirPicker { device: root.device }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("开始采集"); onClicked: root.device.onTestStart() }
        Button { Layout.fillWidth: true; text: qsTr("停止采集"); onClicked: root.device.onTestStop() }
    }
}
