// SqafConnection —— 视强云台的「设备连接」分区（串口 · Pelco-D）。官邸自己的 QML。
//
// 布局个性化下放到这里：C++ 那头只交一个 URL，怎么摆、摆几行、按钮放哪儿，本文件说了算。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备连接")

    // 五个下拉：C++ 交一张字符串表 + 一个下标，**枚举不跨过来**。
    FieldRow {
        label: qsTr("串口")
        ChoiceField { Layout.fillWidth: true
                      model: root.device.serialPortOptions
                      tips: root.device.serialPortTips
                      value: root.device.serialPortIndex
                      onCommitted: function (i) { root.device.serialPortIndex = i } }
    }
    FieldRow {
        label: qsTr("波特率")
        ChoiceField { Layout.fillWidth: true
                      model: root.device.baudRateOptions
                      value: root.device.baudRateIndex
                      onCommitted: function (i) { root.device.baudRateIndex = i } }
    }
    FieldRow {
        label: qsTr("数据位")
        ChoiceField { Layout.fillWidth: true
                      model: root.device.dataBitsOptions
                      value: root.device.dataBitsIndex
                      onCommitted: function (i) { root.device.dataBitsIndex = i } }
    }
    FieldRow {
        label: qsTr("停止位")
        ChoiceField { Layout.fillWidth: true
                      model: root.device.stopBitsOptions
                      value: root.device.stopBitsIndex
                      onCommitted: function (i) { root.device.stopBitsIndex = i } }
    }
    FieldRow {
        label: qsTr("校验位")
        ChoiceField { Layout.fillWidth: true
                      model: root.device.parityOptions
                      value: root.device.parityIndex
                      onCommitted: function (i) { root.device.parityIndex = i } }
    }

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
