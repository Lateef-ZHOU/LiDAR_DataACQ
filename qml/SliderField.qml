// SliderField —— 单值滑块 + 右侧读数。ParamForSlider 的对应物。
//
// 形制与 ValueField / BoolField / ChoiceField 同构：
//   · `bar.value` = 控件此刻的样子（**Qt 自己会写它**——一拖就变）；
//   · `value`     = 已认可的值，持值方说了算；
//   · `committed` = "用户把它拖到这儿了"，**不替人改 value**。
// **bar.value 绝不能绑定**（第四次判例）：绑了之后第一次拖动就打断，此后 C++ 那头再改就推不下来。
//
// ── 这里搬过来两样原先长在参数对象身上的机制 ──────────────────────────────────
// ① **滑停才提交**（原来是 C++ 里一只 QTimer）：拖一次滑块会走过几十个像素，每一格都记一条
//    日志就是刷屏（2026-09-21 用户报过）。故跟手的只有读数，`committed` 等 250 ms 没新动作再发。
//    用"静置"而不是 `pressed` 变假：键盘方向键与滚轮都不产生按下/松开，静置这条三种路子通吃。
// ② **按步长吸附，但不给 stepSize**（2026-09-21 用户：两个云台的滑块长得不一样）：
//    FluentWinUI3 只要 stepSize 非零就在轨道上下各画一排刻度（画 floor(steps)+1 个）——
//    视强 62 格密密麻麻、铭辰 400 格糊成两条实线。故自己在 onMoved 里吸附，视觉上照样一格一格走。
//
// 拖动期间（按住 或 静置未到）不把 value 同步回控件，免得跟手抖。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: root
    property real value: 0
    property real from: 0
    property real to: 1
    property real stepSize: 1
    property int decimals: 0
    signal committed(real newValue)

    spacing: 6
    Layout.fillWidth: true

    function snap(v) {
        return Math.round(v / root.stepSize) * root.stepSize
    }
    function settled() {
        return !bar.pressed && !settle.running
    }

    Slider {
        id: bar
        Layout.fillWidth: true
        from: root.from
        to: root.to
        onMoved: {
            bar.value = root.snap(bar.value)
            settle.restart()
        }
        Component.onCompleted: bar.value = root.value
    }

    Timer {
        id: settle
        interval: 250
        onTriggered: {
            root.committed(root.snap(bar.value))
            bar.value = root.value // 收口：持值方没认（钳了 / 拒了）就弹回去
        }
    }

    onValueChanged: if (root.settled()) bar.value = root.value

    Label {
        text: root.snap(bar.value).toFixed(root.decimals)
        horizontalAlignment: Text.AlignRight
        Layout.preferredWidth: 46
        font.family: "Consolas" // 纯数字，等宽对齐；不掺中文（中文会回退到宋体）
    }
}
