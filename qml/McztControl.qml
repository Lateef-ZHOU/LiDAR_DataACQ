// McztControl —— 铭辰云台的「设备控制」分区：速度 / 前往 / 扇扫与循环 + 族级的安装标定。
//
// **动作一律直发**（不起 run、不拿锁、不等到位）：这里是测试用的控制，随时能被下一条命令打断。
// 验锁在 Device::send 里统一做——被任务占着就拒并记一条，界面不做门控（见记忆 feedback_no_ui_gating）。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("设备控制")

    Label { text: qsTr("速度"); font.bold: true }
    ParamRow { param: root.device.panSpeed }
    ParamRow { param: root.device.tiltSpeed }

    Label { text: qsTr("前往"); font.bold: true; Layout.topMargin: 6 }
    ParamRow { param: root.device.worldAzimuth }
    ParamRow { param: root.device.worldElevation }
    Button {
        Layout.fillWidth: true
        text: qsTr("前往世界角")
        onClicked: root.device.onGoWorld()
    }
    ParamRow { param: root.device.pan }
    ParamRow { param: root.device.tilt }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("前往水平"); onClicked: root.device.onGoPan() }
        Button { Layout.fillWidth: true; text: qsTr("前往垂直"); onClicked: root.device.onGoTilt() }
    }

    Label { text: qsTr("扇扫与循环"); font.bold: true; Layout.topMargin: 6 }
    ParamRow { param: root.device.panScan }
    ParamRow { param: root.device.tiltScan }
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 6
        rowSpacing: 6
        Button { Layout.fillWidth: true; text: qsTr("水平扇扫"); onClicked: root.device.onPanScan() }
        Button { Layout.fillWidth: true; text: qsTr("水平循环"); onClicked: root.device.onPanRotate() }
        Button { Layout.fillWidth: true; text: qsTr("垂直扇扫"); onClicked: root.device.onTiltScan() }
        Button { Layout.fillWidth: true; text: qsTr("停止");     onClicked: root.device.onStopMotion() }
    }

    // 族层那一段：官邸把它组合进自己这块分区的末尾（见 GimbalCalibration.qml 头注）
    GimbalCalibration { device: root.device }
}
