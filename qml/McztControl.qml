// McztControl —— 铭辰云台的「设备控制」分区：**只剩本卡特有的**——速度 / 扇扫与循环。
//
// 两组目标角、前往云台系 / 世界系、立即停止、安装标定 2026-09-21 全部上收到族层那块「状态与定位」
// （GimbalSection.qml）；单轴前往同日删除（用户：用不上，两轴一起前往就够）。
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

    Label { text: qsTr("扇扫与循环"); font.bold: true; Layout.topMargin: 6 }
    ParamStrip { params: [root.device.panScan, root.device.tiltScan] }
    // 按轴分两列、按动作分两行：上排扇扫、下排循环，右下那格是本卡**没有**的档。
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 6
        rowSpacing: 6
        Button { Layout.fillWidth: true; text: qsTr("水平扇扫"); onClicked: root.device.onPanScan() }
        Button { Layout.fillWidth: true; text: qsTr("垂直扇扫"); onClicked: root.device.onTiltScan() }
        Button { Layout.fillWidth: true; text: qsTr("水平循环"); onClicked: root.device.onPanRotate() }
        // **这个 disable 不是交互门控**（那条纪律见记忆 feedback_no_ui_gating，禁的是"按运行状态
        // 动态启停"）：俯仰轴**根本没有循环档**——协议如此，McztTiltMeta 连 rotate() 都没有、
        // 写了当场编不过。摆一个灰的而不是干脆不摆，是为了让人看得见"这一格是空的"，
        // 免得对着三个按钮猜第四个去哪了。
        Button { Layout.fillWidth: true; text: qsTr("垂直循环"); enabled: false }
    }
    Label {
        text: qsTr("俯仰轴没有循环档（协议不支持）。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
        Layout.fillWidth: true
    }

    // 与「状态与定位」那颗**是同一个动作**（onStopMotion），故名字也一样——
    // 两处叫法不同会让人以为是两种停法（用户 2026-09-21）。摆两处是因为两处都用得着。
    Button {
        Layout.fillWidth: true
        Layout.topMargin: 4
        text: qsTr("立即停止")
        onClicked: root.device.onStopMotion()
    }
}
