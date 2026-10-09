// SimGimbalConnection —— 虚拟云台的「设备连接」分区：没有物理参数，连接就是起一台虚拟电机。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备连接")

    Label {
        text: qsTr("虚拟电机：出生在水平 0°、俯仰 0°，按节拍回报位形；连接即起、断开即停。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        Layout.fillWidth: true
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("连接"); onClicked: root.device.onConnect() }
        Button { Layout.fillWidth: true; text: qsTr("断开"); onClicked: root.device.onDisconnect() }
    }
}
