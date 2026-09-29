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
               ? [root.net.networkInterface, root.net.hostIPv4, root.net.deviceMAC, root.net.deviceIPv4]
               : [root.net.networkInterface, root.net.hostIPv4, root.net.deviceIPv4]
        delegate: ParamRow {
            required property var modelData
            param: modelData
            Layout.fillWidth: true
        }
    }

    // ── ⚙两个端口已从参数对象摊平成普通属性（2026-09-29）────────────────────────────
    // 对照上面那个 Repeater 看：**那边是 C++ 对象告诉界面该画什么**（kind / texts / hints /
    // commit 一整套 skin 契约），这边是**界面自己摆一个输入框、只问 C++ 要值和边界**。
    // 校验全在 IntField 的 IntValidator 里，两边都不写判断；边界经 CONSTANT 属性流下来，一份账。
    // 提示词也搬回了界面 —— 参数对象不再带 QLabel。
    //
    // **两个端口一起换**（用户 2026-09-29 报：只换一个，两行的记日志行为就不一致了）——
    // 同族同校验器的东西不能在同一块分区里存两种写法。日志归 C++ 的写口，见 PcapNetworkCard。
    component PortRow: RowLayout {
        id: row
        property alias label: name.text
        property alias value: box.value
        signal edited(int v)
        Layout.fillWidth: true
        spacing: 8
        Label { id: name; Layout.preferredWidth: 120; Layout.alignment: Qt.AlignVCenter; elide: Text.ElideRight }
        IntField {
            id: box
            Layout.fillWidth: true
            Layout.preferredWidth: 80
            minimum: root.net.portMin
            maximum: root.net.portMax
            // 用 id 不用 parent：内联组件里 parent 指的是视觉父项，能对但含义绕，
            // 写成 id 让"这一发是交给本行的"一眼可见。
            onCommitted: function (v) { row.edited(v) }
        }
    }

    PortRow { label: qsTr("本机端口"); value: root.net.hostPort
              onEdited: function (v) { root.net.hostPort = v } }
    PortRow { label: qsTr("设备端口"); value: root.net.devicePort
              onEdited: function (v) { root.net.devicePort = v } }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("连接"); onClicked: root.net.requestConnect() }
        Button { Layout.fillWidth: true; text: qsTr("断开"); onClicked: root.net.requestDisconnect() }
    }
}
