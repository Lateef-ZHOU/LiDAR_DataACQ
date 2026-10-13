// SimCardConnection —— 虚拟采集卡的「设备连接」分区：真卡连网卡，虚拟卡架到一台云台上、连着风场。
//
// 云台只在按「连接」那一刻生效（架上去就不动了，换一台要重连）；风场住 device.field（WindFieldSource，
// C++ 持值），这里只是它的壳，改了下一拍进场景——之后的帧按新风场合成、「风场真值」图跟着变，任务跑着也能改
// （场景不是设备设置）。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备连接")

    Label { text: qsTr("架在哪台云台上"); font.bold: true }
    FieldRow {
        label: qsTr("云台")
        ChoiceField { Layout.fillWidth: true
                      model: root.device.mountNames
                      value: root.device.mount
                      onCommitted: function (i) { root.device.mount = i } }
    }
    Label {
        text: qsTr("采样时实时取这台云台此刻的指向合成，云台没有指向就采不了；单卡测试的角度软件不记录，与真卡一样。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        Layout.fillWidth: true
    }

    Label { text: qsTr("虚拟风场"); font.bold: true; Layout.topMargin: 6 }
    FieldRow {
        label: qsTr("风场类型")
        ChoiceField { Layout.fillWidth: true
                      model: root.device.field.kinds
                      value: root.device.field.kind
                      onCommitted: function (i) { root.device.field.kind = i } }
    }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("风速（m/s）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: 0; maximum: 100
                        value: root.device.field.speed
                        onCommitted: function (v) { root.device.field.speed = v } }
        }
        FieldStrip.Col {
            label: qsTr("风向（°，来向）")
            RealField { Layout.fillWidth: true; decimals: 0; minimum: 0; maximum: 360
                        value: root.device.field.direction
                        onCommitted: function (v) { root.device.field.direction = v } }
        }
        FieldStrip.Col {
            label: qsTr("垂直速度（m/s）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: -20; maximum: 20
                        value: root.device.field.vertical
                        onCommitted: function (v) { root.device.field.vertical = v } }
        }
    }
    // 线性剪切才有的三项：地面值在上面那排，这里是每千米的增量与顶高（之上取顶值）。
    FieldStrip {
        visible: root.device.field.kind === 1
        FieldStrip.Col {
            label: qsTr("风速增量（m/s 每 km）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: -50; maximum: 50
                        value: root.device.field.speedGain
                        onCommitted: function (v) { root.device.field.speedGain = v } }
        }
        FieldStrip.Col {
            label: qsTr("风向增量（° 每 km）")
            RealField { Layout.fillWidth: true; decimals: 0; minimum: -180; maximum: 180
                        value: root.device.field.directionGain
                        onCommitted: function (v) { root.device.field.directionGain = v } }
        }
        FieldStrip.Col {
            label: qsTr("顶高（m）")
            RealField { Layout.fillWidth: true; decimals: 0; minimum: 10; maximum: 20000
                        value: root.device.field.top
                        onCommitted: function (v) { root.device.field.top = v } }
        }
    }
    Label {
        text: qsTr("定常、水平均匀，只随高度变；同一高度上各束看到同一个风，反演误差因此可知。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        Layout.fillWidth: true
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("连接"); onClicked: root.device.onConnect() }
        Button { Layout.fillWidth: true; text: qsTr("断开"); onClicked: root.device.onDisconnect() }
    }
}
