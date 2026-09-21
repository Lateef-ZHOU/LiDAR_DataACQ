// SqafConnection —— 视强云台的「设备连接」分区（串口 · Pelco-D）。官邸自己的 QML。
//
// 布局个性化下放到这里：C++ 那头只交一个 URL，怎么摆、摆几行、按钮放哪儿，本文件说了算。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("设备连接")

    ParamRow { param: root.device.serialPort }
    ParamRow { param: root.device.baudRate }
    ParamRow { param: root.device.dataBits }
    ParamRow { param: root.device.stopBits }
    ParamRow { param: root.device.parity }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button {
            Layout.fillWidth: true
            text: qsTr("连接")
            onClicked: root.device.onSerialConnect()
        }
        Button {
            Layout.fillWidth: true
            text: qsTr("断开")
            onClicked: root.device.onSerialDisconnect()
        }
    }
}
