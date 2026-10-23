// PcapCard —— 网口设备的完整连接分区。官邸通过创建参数直接交入自己的 net。
// 四台网口设备（铭辰云台 / 国实卡 / 国耀卡两规格）共用，
// 对应 C++ 那头同样四台共用的 PcapNetworkCard（它只持值，不是控件）。
//
// **设备 MAC 可选**：传空 = 这台支持完整 ARP，界面就不出这一行（由 PcapHandle 的 ARP 学习补）
// ——那一行的 visible 绑 net.hasDeviceMAC。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var net
    Layout.fillWidth: true
    title: qsTr("设备连接")

    // **界面自己摆框、只问 C++ 要值和边界**。校验全在各 *Field 的 validator 里，两边都不写判断；
    // 边界经 CONSTANT 属性流下来，一份账。提示词住界面，日志归 C++ 的写口（见 PcapNetworkCard）
    // ——写口记才漏不掉。
    FieldRow {
        label: qsTr("网卡")
        ChoiceField { Layout.fillWidth: true
                      model: root.net.networkInterfaceOptions
                      tips: root.net.networkInterfaceTips
                      value: root.net.networkInterfaceIndex
                      onCommitted: function (i) { root.net.networkInterfaceIndex = i } }
    }

    // 一行 = 提示词 + 一个输入框，壳是共用的 FieldRow.qml。
    FieldRow {
        label: qsTr("本机 IPv4")
        IPv4Field { Layout.fillWidth: true; Layout.preferredWidth: 120
                    value: root.net.hostIPv4
                    onCommitted: function (v) { root.net.hostIPv4 = v } }
    }
    FieldRow {
        label: qsTr("本机端口")
        IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                   minimum: root.net.portMin; maximum: root.net.portMax
                   value: root.net.hostPort
                   onCommitted: function (v) { root.net.hostPort = v } }
    }
    FieldRow {
        label: qsTr("设备 MAC")
        visible: root.net.hasDeviceMAC // 空 = 本台走 ARP，这一行压根不出
        MacField { Layout.fillWidth: true; Layout.preferredWidth: 140
                   value: root.net.deviceMAC
                   onCommitted: function (v) { root.net.deviceMAC = v } }
    }
    FieldRow {
        label: qsTr("设备 IPv4")
        IPv4Field { Layout.fillWidth: true; Layout.preferredWidth: 120
                    value: root.net.deviceIPv4
                    onCommitted: function (v) { root.net.deviceIPv4 = v } }
    }
    FieldRow {
        label: qsTr("设备端口")
        IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                   minimum: root.net.portMin; maximum: root.net.portMax
                   value: root.net.devicePort
                   onCommitted: function (v) { root.net.devicePort = v } }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("连接"); onClicked: root.net.requestConnect() }
        Button { Layout.fillWidth: true; text: qsTr("断开"); onClicked: root.net.disconnectRequested() }
    }
}
