// SqafControl —— 视强云台的「设备控制」分区：**只剩本卡特有的**——九宫格点动 + 速度 + 云台指令。
//
// 角度目标、前往云台系 / 世界系、立即停止、安装标定 2026-09-21 全部上收到族层那块「状态与定位」
// （GimbalSection.qml）——每台云台都有的东西不该两边各写一份。
// 九宫格：按下发、松开停（与 Widgets 版 QToolButton 的 pressed / released 同语义）。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("设备控制")

    // 一个方向键。按住持续走，松手停。
    // **格子要方的**（2026-09-21 用户）：宽高都由 pad.cell 定死，不交给布局去拉——
    // GridLayout 里 fillWidth 会把格子按右栏宽度摊平，高度却只有 minimumHeight，于是成了扁矩形。
    component DirButton: Button {
        property var press: null
        width: pad.cell
        height: pad.cell
        // 不 flat：方格看得见才叫方方正正（Widgets 版那个 autoRaise 是悬停才显形，这里不学）
        font.pointSize: 20
        font.bold: true
        onPressed: if (press) press()
        onReleased: root.device.onStop()
    }

    Label { text: qsTr("方向点动"); font.bold: true }

    // Grid（不是 GridLayout）：格子尺寸自己说了算，整块居中摆
    Item {
        Layout.fillWidth: true
        implicitHeight: pad.implicitHeight

        Grid {
            id: pad
            anchors.horizontalCenter: parent.horizontalCenter
            columns: 3
            spacing: 6
            // 按右栏宽度均分，但封顶——右栏一宽就把按钮撑成大方块不好看
            property real cell: Math.min(64, (parent.width - 2 * spacing) / 3)

            DirButton { text: "↖"; press: () => root.device.onDirLeftUp() }
            DirButton { text: "↑"; press: () => root.device.onDirUp() }
            DirButton { text: "↗"; press: () => root.device.onDirRightUp() }
            DirButton { text: "←"; press: () => root.device.onDirLeft() }
            DirButton { text: "■" } // 中心：停。不给 press——松手那一下本来就发停止，按下再发一次是多余的
            DirButton { text: "→"; press: () => root.device.onDirRight() }
            DirButton { text: "↙"; press: () => root.device.onDirLeftDown() }
            DirButton { text: "↓"; press: () => root.device.onDirDown() }
            DirButton { text: "↘"; press: () => root.device.onDirRightDown() }
        }
    }

    // ⚙已摊平。Pelco-D 的速度就是一个字节，步长恒 1、不留小数。
    FieldRow {
        label: qsTr("水平速度")
        SliderField { Layout.fillWidth: true
                      from: root.device.speedMin; to: root.device.speedMax
                      value: root.device.hSpeed
                      onCommitted: function (v) { root.device.hSpeed = v } }
    }
    FieldRow {
        label: qsTr("垂直速度")
        SliderField { Layout.fillWidth: true
                      from: root.device.speedMin; to: root.device.speedMax
                      value: root.device.vSpeed
                      onCommitted: function (v) { root.device.vSpeed = v } }
    }

    Label { text: qsTr("云台指令"); font.bold: true; Layout.topMargin: 6 }

    FieldRow {
        label: qsTr("预置位")
        IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                   minimum: root.device.presetMin; maximum: root.device.presetMax
                   value: root.device.preset
                   onCommitted: function (v) { root.device.preset = v } }
    }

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
}
