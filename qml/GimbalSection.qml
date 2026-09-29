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

    // ── 实时角度：**四个读数并排一行**（2026-09-21 用户：右栏够宽，别占两行）──
    // 四列等宽，每列「上名目 + 下读数」。
    // 读数用等宽字体（数位对齐）。**只在纯数字处用**：Consolas 没有中文字形，一掺中文 Qt 就去
    // 回退表里捞，捞上来的往往正是宋体——日志那块因此不指定等宽（见 LogSection.qml）。
    component Readout: Label {
        color: palette.placeholderText
        Layout.fillWidth: true
        Layout.preferredWidth: 64 // 等宽平分只要求各列**彼此相等**，不要求谎称只要 10 像素——虚报会让上层算出的最小宽度偏小
        elide: Text.ElideRight
    }
    component ReadoutValue: Label {
        text: "—"
        font.family: "Consolas"
        font.pointSize: 13
        Layout.fillWidth: true
        Layout.preferredWidth: 64 // 同上，与名目列同宽
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 4
        columnSpacing: 10
        rowSpacing: 2

        Readout { text: qsTr("云台水平") }
        Readout { text: qsTr("云台俯仰") }
        Readout { text: qsTr("世界方位") }
        Readout { text: qsTr("世界高度") }
        ReadoutValue { id: pan }
        ReadoutValue { id: tilt }
        ReadoutValue { id: azimuth }
        ReadoutValue { id: elevation }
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
    // ⚙已摊平：三个框自持值，改完**三个一起**递进 applyMounting —— 标定是一件事，
    // 三个角是它的三个分量；拆成三个调用就得在某处再凑齐，那个"某处"迟早漏掉一个。
    // 初值由 C++ 交（mounting_ 读回来）；此后 C++ 不再写这三个数，故无需 NOTIFY。
    FieldStrip {
        id: mount
        function apply() { root.device.onApplyMounting(az.value, el.value, roll.value) }
        FieldStrip.Col {
            label: qsTr("零位方位角（°）")
            RealField { id: az; Layout.fillWidth: true
                        minimum: root.device.azimuthMin; maximum: root.device.azimuthMax
                        value: root.device.mountAzimuth
                        onCommitted: function (v) { az.value = v; mount.apply() } }
        }
        FieldStrip.Col {
            label: qsTr("零位高度角（°）")
            RealField { id: el; Layout.fillWidth: true
                        minimum: root.device.elevationMin; maximum: root.device.elevationMax
                        value: root.device.mountElevation
                        onCommitted: function (v) { el.value = v; mount.apply() } }
        }
        FieldStrip.Col {
            label: qsTr("零位横滚角（°）")
            RealField { id: roll; Layout.fillWidth: true
                        minimum: -180; maximum: 180
                        value: root.device.mountRoll
                        onCommitted: function (v) { roll.value = v; mount.apply() } }
        }
    }
    Label {
        text: qsTr("改动即生效，不必另按设定。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
    }

    // ── 前往云台系：两轴一起（单轴是型号特有的，在官邸那块）──
    Label { text: qsTr("前往云台系"); font.bold: true; Layout.topMargin: 8 }
    // ⚙已摊平，而且**C++ 侧零存储**：这两个是一次性动作的入参，按「页面重建后该不该还在
    // → 不该」的判据就住界面，点按钮时当实参递下去。
    // **谁持值谁回写**：committed 只是"新的合法值出现了"这条通知，它不替人改 value。
    // C++ 持值那几处（PcapCard）靠 NOTIFY 绕回来写，这里 QML 自己持值，就自己写。
    // 初值走 value 绑定而不是 Component.onCompleted —— 后者在实例上再写一份会**覆盖**
    // ValueField 自带的那份（同一个附加属性、同一个处理槽）；绑定在首次提交时被赋值打断，
    // 那正是"此后归界面自己管"的意思。
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("水平角（°）")
            RealField { id: tPan; Layout.fillWidth: true
                        minimum: root.device.panMin; maximum: root.device.panMax
                        value: root.device.panMin
                        onCommitted: function (v) { tPan.value = v } }
        }
        FieldStrip.Col {
            label: qsTr("俯仰角（°）")
            RealField { id: tTilt; Layout.fillWidth: true
                        minimum: root.device.tiltMin; maximum: root.device.tiltMax
                        value: root.device.tiltMin
                        onCommitted: function (v) { tTilt.value = v } }
        }
    }
    Button {
        Layout.fillWidth: true
        text: qsTr("前往云台角")
        onClicked: root.device.onGoGimbal(tPan.value, tTilt.value)
    }

    // ── 前往世界系：经族口 gimbalOf 减安装标定 + 逆运动学，解不出会记一条 ──
    Label { text: qsTr("前往世界系"); font.bold: true; Layout.topMargin: 8 }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("世界方位（°）")
            RealField { id: tAz; Layout.fillWidth: true
                        minimum: root.device.azimuthMin; maximum: root.device.azimuthMax
                        value: root.device.azimuthMin
                        onCommitted: function (v) { tAz.value = v } }
        }
        FieldStrip.Col {
            label: qsTr("世界高度（°）")
            RealField { id: tEl; Layout.fillWidth: true
                        minimum: root.device.elevationMin; maximum: root.device.elevationMax
                        value: root.device.elevationMin
                        onCommitted: function (v) { tEl.value = v } }
        }
    }
    Button {
        Layout.fillWidth: true
        text: qsTr("前往世界角")
        onClicked: root.device.onGoWorld(tAz.value, tEl.value)
    }

    Button {
        Layout.fillWidth: true
        Layout.topMargin: 8
        text: qsTr("立即停止")
        onClicked: root.device.onStopMotion()
    }
}
