// McztControl —— 铭辰云台的「设备控制」分区：**只剩本卡特有的**——速度 / 单轴前往 / 扇扫与循环。
//
// 两组目标角、前往云台系 / 世界系、立即停止、安装标定 2026-09-21 全部上收到族层那块「状态与定位」
// （GimbalSection.qml）。单轴前往留在这儿是因为**只有本卡能**（视强的角度定位只能两轴一起），
// 目标角直接读族里那一对，不另立一份输入框。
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

    Label { text: qsTr("单轴前往"); font.bold: true; Layout.topMargin: 6 }
    Label {
        text: qsTr("目标角取「状态与定位」里那一对。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("只走水平"); onClicked: root.device.onGoPan() }
        Button { Layout.fillWidth: true; text: qsTr("只走垂直"); onClicked: root.device.onGoTilt() }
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
        Button { Layout.fillWidth: true; text: qsTr("停止扫描"); onClicked: root.device.onStopMotion() }
    }
}
