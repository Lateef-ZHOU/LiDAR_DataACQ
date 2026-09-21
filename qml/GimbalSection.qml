// GimbalSection —— 云台族的统一分区「状态与定位」。**两台云台一字不差**，由族层供给（GMBDevice::sectionUrls）。
//
// **凡是每台云台都有的，都收在这里**（2026-09-21 用户提的）：
//   实时角度读数 + 安装标定 + 前往云台系 + 前往世界系 + 立即停止。
// 于是视强也自动有了「前往世界角」——从前只有铭辰有，纯属两边各写各的。
// 官邸那块分区随之只剩**这台特有的**动作（视强的九宫格 / 预置位 / 自检，铭辰的单轴前往 / 扇扫 / 循环）。
//
// 数据走的还是角度图那条主线程通路——接 GMBAngleChart::appended，不另开一条：真源只有一份。
// **动作一律直发**（不起 run、不拿锁、不等到位）：验锁在 Device::send 里统一做，被任务占着就拒并记一条。
// 界面不做门控（见记忆 feedback_no_ui_gating）。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("状态与定位")

    function fmt(v) {
        return (v === undefined || isNaN(v)) ? "—" : v.toFixed(2) + "°"
    }

    // ── 实时角度 ──
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 16
        rowSpacing: 2

        // 读数用等宽（数位对齐）。**只在纯数字处用**：Consolas 没有中文字形，一掺中文 Qt 就去
        // 回退表里捞，捞上来的往往正是宋体——日志那块因此不指定等宽（见 LogSection.qml）。
        Label { text: qsTr("云台水平"); color: palette.placeholderText }
        Label { text: qsTr("云台俯仰"); color: palette.placeholderText }
        Label { id: pan;  text: "—"; font.family: "Consolas"; font.pointSize: 13 }
        Label { id: tilt; text: "—"; font.family: "Consolas"; font.pointSize: 13 }

        Label { text: qsTr("世界方位"); color: palette.placeholderText; Layout.topMargin: 6 }
        Label { text: qsTr("世界高度"); color: palette.placeholderText; Layout.topMargin: 6 }
        Label { id: azimuth;   text: "—"; font.family: "Consolas"; font.pointSize: 13 }
        Label { id: elevation; text: "—"; font.family: "Consolas"; font.pointSize: 13 }
    }

    Connections {
        target: root.device ? root.device.angleChart : null
        function onAppended(t, p, ti, az, el) {
            pan.text = root.fmt(p)
            tilt.text = root.fmt(ti)
            azimuth.text = root.fmt(az)
            elevation.text = root.fmt(el)
        }
    }

    // ── 安装标定：**改动即设定，没有「设定」按钮**（2026-09-20 用户：实际用起来老是忘了按）。
    // 写不进（被占用 / 越界）由 applyMounting 记日志——不禁控件，只拒并出声。
    Label { text: qsTr("安装标定"); font.bold: true; Layout.topMargin: 8 }
    ParamRow { param: root.device.mountAzimuth }
    ParamRow { param: root.device.mountElevation }
    ParamRow { param: root.device.mountRoll }
    Label {
        text: qsTr("改动即生效，不必另按设定。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    // ── 前往云台系：两轴一起（单轴是型号特有的，在官邸那块）──
    Label { text: qsTr("前往云台系"); font.bold: true; Layout.topMargin: 8 }
    ParamRow { param: root.device.targetPan }
    ParamRow { param: root.device.targetTilt }
    Button {
        Layout.fillWidth: true
        text: qsTr("前往云台角")
        onClicked: root.device.onGoGimbal()
    }

    // ── 前往世界系：经族口 gimbalOf 减安装标定 + 逆运动学，解不出会记一条 ──
    Label { text: qsTr("前往世界系"); font.bold: true; Layout.topMargin: 8 }
    ParamRow { param: root.device.targetAzimuth }
    ParamRow { param: root.device.targetElevation }
    Button {
        Layout.fillWidth: true
        text: qsTr("前往世界角")
        onClicked: root.device.onGoWorld()
    }

    Button {
        Layout.fillWidth: true
        Layout.topMargin: 8
        text: qsTr("立即停止")
        onClicked: root.device.onStopMotion()
    }
}
