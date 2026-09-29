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
    // ⚙已摊平。**decimals 归界面**（该显示几位小数是看的人的事）；吸附与钳值归 C++ 写口
    // （协议分辨率 0.1 °/s 是协议的事）；滑停才提交归 SliderField（那是"别刷屏"）。
    FieldRow {
        label: qsTr("水平速度（°/s）")
        SliderField { Layout.fillWidth: true; decimals: 1
                      from: root.device.speedStep; to: root.device.panSpeedMax
                      stepSize: root.device.speedStep
                      value: root.device.panSpeed
                      onCommitted: function (v) { root.device.panSpeed = v } }
    }
    FieldRow {
        label: qsTr("俯仰速度（°/s）")
        SliderField { Layout.fillWidth: true; decimals: 1
                      from: root.device.speedStep; to: root.device.tiltSpeedMax
                      stepSize: root.device.speedStep
                      value: root.device.tiltSpeed
                      onCommitted: function (v) { root.device.tiltSpeed = v } }
    }

    Label { text: qsTr("扇扫与循环"); font.bold: true; Layout.topMargin: 6 }
    // ⚙已摊平，**C++ 侧零存储**：四个角只在点「扇扫」那一刻被读，故住界面，点按钮时当实参递下去。
    // **两组角的约束正好相反**，这正是不把"范围输入框"抽成一个控件的理由：
    //   · 水平：起点 / 终点互不约束——方位是环面，150° → 30° 是合法的反向扫；
    //   · 垂直：下限不得高于上限——俯仰不绕圈，两个框的 validator 互相咬住对方的当前值。
    // 上下限四个数直接用族层交出来的行程（就是 McztVocab 那四个常量，一份账）。
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("水平扇扫（°，起点 → 终点）")
            Layout.preferredWidth: 160 // 两个框，别把最小宽度报小了
            RealField { id: panFrom; Layout.fillWidth: true
                        minimum: root.device.panMin; maximum: root.device.panMax
                        value: 30
                        onCommitted: function (v) { panFrom.value = v } }
            RealField { id: panTo; Layout.fillWidth: true
                        minimum: root.device.panMin; maximum: root.device.panMax
                        value: 150
                        onCommitted: function (v) { panTo.value = v } }
        }
        FieldStrip.Col {
            label: qsTr("垂直扇扫（°，下限 ~ 上限）")
            Layout.preferredWidth: 160
            RealField { id: tiltLo; Layout.fillWidth: true
                        minimum: root.device.tiltMin; maximum: tiltHi.value
                        value: 10
                        onCommitted: function (v) { tiltLo.value = v } }
            RealField { id: tiltHi; Layout.fillWidth: true
                        minimum: tiltLo.value; maximum: root.device.tiltMax
                        value: 60
                        onCommitted: function (v) { tiltHi.value = v } }
        }
    }
    // 按轴分两列、按动作分两行：上排扇扫、下排循环，右下那格是本卡**没有**的档。
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 6
        rowSpacing: 6
        Button { Layout.fillWidth: true; text: qsTr("水平扇扫"); onClicked: root.device.onPanScan(panFrom.value, panTo.value) }
        Button { Layout.fillWidth: true; text: qsTr("垂直扇扫"); onClicked: root.device.onTiltScan(tiltLo.value, tiltHi.value) }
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
