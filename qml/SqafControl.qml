// SqafControl —— 视强云台的「设备控制」分区：九宫格点动 + 角度 + 云台指令 + 族级的安装标定。
//
// 九宫格：按下发、松开停（与 Widgets 版 QToolButton 的 pressed / released 同语义）。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("设备控制")

    // 一个方向键。按住持续走，松手停。
    component DirButton: Button {
        property var press: null
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 48
        flat: true
        font.pointSize: 20
        font.bold: true
        onPressed: if (press) press()
        onReleased: root.device.onStop()
    }

    Label { text: qsTr("方向与角度"); font.bold: true }

    GridLayout {
        Layout.fillWidth: true
        columns: 3
        columnSpacing: 4
        rowSpacing: 4

        DirButton { text: "↖"; press: () => root.device.onDirLeftUp() }
        DirButton { text: "↑"; press: () => root.device.onDirUp() }
        DirButton { text: "↗"; press: () => root.device.onDirRightUp() }
        DirButton { text: "←"; press: () => root.device.onDirLeft() }
        Button {
            text: "■"
            flat: true
            font.pointSize: 20
            font.bold: true
            Layout.fillWidth: true
            Layout.minimumHeight: 48
            onClicked: root.device.onStop()
        }
        DirButton { text: "→"; press: () => root.device.onDirRight() }
        DirButton { text: "↙"; press: () => root.device.onDirLeftDown() }
        DirButton { text: "↓"; press: () => root.device.onDirDown() }
        DirButton { text: "↘"; press: () => root.device.onDirRightDown() }
    }

    ParamRow { param: root.device.hSpeed }
    ParamRow { param: root.device.vSpeed }
    ParamRow { param: root.device.hAngle }
    ParamRow { param: root.device.vAngle }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("前往角度"); onClicked: root.device.onGoAngle() }
        Button { Layout.fillWidth: true; text: qsTr("立即停止"); onClicked: root.device.onStop() }
    }

    Label { text: qsTr("云台指令"); font.bold: true; Layout.topMargin: 6 }

    ParamRow { param: root.device.preset }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 6
        rowSpacing: 6

        Button { Layout.fillWidth: true; text: qsTr("设置预置位");   onClicked: root.device.onSetPreset() }
        Button { Layout.fillWidth: true; text: qsTr("取消预置位");   onClicked: root.device.onRecallPreset() }
        Button { Layout.fillWidth: true; text: qsTr("开启自检");     onClicked: root.device.onSelfCheckOn() }
        Button { Layout.fillWidth: true; text: qsTr("关闭自检");     onClicked: root.device.onSelfCheckOff() }
        Button { Layout.fillWidth: true; text: qsTr("角度实时回传"); onClicked: root.device.onAngleRealtime() }
        Button { Layout.fillWidth: true; text: qsTr("角度手动查询"); onClicked: root.device.onAngleQuery() }
        Button { Layout.fillWidth: true; text: qsTr("查询水平角");   onClicked: root.device.onQueryH() }
        Button { Layout.fillWidth: true; text: qsTr("查询俯仰角");   onClicked: root.device.onQueryV() }
    }

    // 族层那一段：官邸把它组合进自己这块分区的末尾（见 GimbalCalibration.qml 头注）
    GimbalCalibration { device: root.device }
}
