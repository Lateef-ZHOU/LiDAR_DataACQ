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

    // 网卡还是参数对象（下拉族尚无 QML 替身），其余五行都已摊平成普通属性 + 输入框。
    // 两种写法摆在一起正好对照：**参数对象那行是 C++ 告诉界面该画什么**（kind / texts /
    // hints / commit 一整套 skin 契约），底下五行是**界面自己摆框、只问 C++ 要值和边界**。
    // 校验全在各 *Field 的 validator 里，两边都不写判断；边界经 CONSTANT 属性流下来，一份账。
    // 提示词也搬回界面 —— 参数对象不再带 QLabel。日志归 C++ 的写口，见 PcapNetworkCard。
    ParamRow { param: root.net.networkInterface; Layout.fillWidth: true }

    // 一行 = 提示词 + 一个输入框。三种输入框只差组件名，故用一个壳套起来（default 属性收子项）。
    component Row: RowLayout {
        property alias label: name.text
        default property alias field: holder.data
        Layout.fillWidth: true
        spacing: 8
        Label { id: name; Layout.preferredWidth: 120; Layout.alignment: Qt.AlignVCenter; elide: Text.ElideRight }
        RowLayout { id: holder; Layout.fillWidth: true }
    }

    Row {
        label: qsTr("本机 IPv4")
        IPv4Field { Layout.fillWidth: true; Layout.preferredWidth: 120
                    value: root.net.hostIPv4
                    onCommitted: function (v) { root.net.hostIPv4 = v } }
    }
    Row {
        label: qsTr("本机端口")
        IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                   minimum: root.net.portMin; maximum: root.net.portMax
                   value: root.net.hostPort
                   onCommitted: function (v) { root.net.hostPort = v } }
    }
    Row {
        label: qsTr("设备 MAC")
        visible: root.net.hasDeviceMAC // 空 = 本台走 ARP，这一行压根不出
        MacField { Layout.fillWidth: true; Layout.preferredWidth: 140
                   value: root.net.deviceMAC
                   onCommitted: function (v) { root.net.deviceMAC = v } }
    }
    Row {
        label: qsTr("设备 IPv4")
        IPv4Field { Layout.fillWidth: true; Layout.preferredWidth: 120
                    value: root.net.deviceIPv4
                    onCommitted: function (v) { root.net.deviceIPv4 = v } }
    }
    Row {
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
        Button { Layout.fillWidth: true; text: qsTr("断开"); onClicked: root.net.requestDisconnect() }
    }
}
