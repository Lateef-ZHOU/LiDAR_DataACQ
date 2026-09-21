// PcapCard —— 网口设备的连接表单。三台网口设备（铭辰云台 / 国实卡 / 国耀卡）共用，
// 对应 C++ 那头同样三台共用的 PcapNetworkCard（它如今只持参数，不再是控件）。
//
// **设备 MAC 可选**：传空 = 这台支持完整 ARP，界面就不出这一行（由 PcapHandle 的 ARP 学习补）。
// 所以行数不是写死的，按 net.deviceMAC 在不在现算一张表——比给那一行套 Loader 干净。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var net
    Layout.fillWidth: true
    spacing: 6

    Repeater {
        model: root.net.deviceMAC
               ? [root.net.networkInterface, root.net.hostIPv4, root.net.hostPort,
                  root.net.deviceMAC, root.net.deviceIPv4, root.net.devicePort]
               : [root.net.networkInterface, root.net.hostIPv4, root.net.hostPort,
                  root.net.deviceIPv4, root.net.devicePort]
        delegate: ParamRow {
            required property var modelData
            param: modelData
            Layout.fillWidth: true
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("连接"); onClicked: root.net.requestConnect() }
        Button { Layout.fillWidth: true; text: qsTr("断开"); onClicked: root.net.requestDisconnect() }
    }
}
