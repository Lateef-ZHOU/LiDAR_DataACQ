// SimGimbalControl —— 虚拟云台的「设备控制」分区：电机的两轴限速。
// 定位（前往云台角 / 世界角、停止、标定）在族层那块「状态与定位」（GimbalSection.qml），这里不重复。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备控制")

    Label { text: qsTr("电机"); font.bold: true }
    FieldRow {
        label: qsTr("水平限速（°/s）")
        SliderField { Layout.fillWidth: true; decimals: 1
                      from: root.device.speedStep; to: root.device.speedMax
                      stepSize: root.device.speedStep
                      value: root.device.panSpeed
                      onCommitted: function (v) { root.device.panSpeed = v } }
    }
    FieldRow {
        label: qsTr("俯仰限速（°/s）")
        SliderField { Layout.fillWidth: true; decimals: 1
                      from: root.device.speedStep; to: root.device.speedMax
                      stepSize: root.device.speedStep
                      value: root.device.tiltSpeed
                      onCommitted: function (v) { root.device.tiltSpeed = v } }
    }
    Label {
        text: qsTr("两轴各按限速匀速走圆周短程，到点即停，没有加减速段。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        Layout.fillWidth: true
    }
}
