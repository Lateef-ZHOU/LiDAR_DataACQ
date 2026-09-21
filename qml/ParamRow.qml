// ParamRow —— 一个参数对象一行。ParamLayout.h 里 addParamRow 的 QML 对应物。
//
// ============================================================
// 参数对象的 QML 契约（C++ 侧见 include/Params/*.h 的「QML 皮」一节，**这里是唯一事实源**）
//
//   kind     "text" | "choice" | "bool" | "slider" | "range-slider"
//   label    提示词（恒定）
//
//   kind = "text"（单值 / 双值 / 范围三族共用这一形）
//     names   各字段的小名；单值为空，双值给两个，范围给「下限 / 上限」
//     texts   各字段当前该显示的文字  ← 唯一的真源，界面只读它
//     hints   各字段的占位提示（恒定）
//     commit(field, text)   提交第 field 个字段
//
//   kind = "choice"      options / index / tip   + select(i)
//   kind = "bool"        checked                 + toggle(b)      （文字就是 label）
//   kind = "slider"      value / minimum / maximum / stepSize / valueText + slide(v)
//                        （整数档与实数档共用这一形，一律按实数交；读数文字由参数对象自己格式化，
//                         界面不猜小数位）
//   kind = "range-slider" lowerValue / upperValue / minimum / maximum + slide(lo, hi)
//
//   信号 skinChanged()：上面凡是会变的属性都拿它当 NOTIFY。
//
// **免疫要"喊一声"**：commit 无论成败都会回一个 skinChanged。值没变就不通知的话，
// 界面上那串坏输入会赖着不走——绑定的世界里，"没变"也得说出来。
// 所以下面每个输入框都不双向绑定，而是「显示跟 texts 走 / 编辑完调 commit」，
// 被顶回去的输入靠 texts 那一发通知自己复原。
// ============================================================
//
// **不做交互门控**（见记忆 feedback_no_ui_gating）：控件不因忙 / 未连接而变灰，
// 拒绝发生在设备那头并记一条日志。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

RowLayout {
    id: root
    required property var param
    spacing: 8
    Layout.fillWidth: true

    // 左栏提示词（勾选框没有——文字长在它自己身上）
    Label {
        visible: root.param.kind !== "bool"
        text: root.param.label ?? ""
        Layout.preferredWidth: 120
        Layout.alignment: Qt.AlignVCenter
        elide: Text.ElideRight
        ToolTip.visible: hovered.hovered && truncated
        ToolTip.text: text
        HoverHandler { id: hovered }
    }

    // ── 文本族：一到两个输入框并排 ──
    Repeater {
        model: root.param.kind === "text" ? root.param.texts.length : 0
        delegate: TextField {
            required property int index
            Layout.fillWidth: true
            Layout.preferredWidth: 10 // 平分右半边，不让内容撑宽
            text: root.param.texts[index]
            placeholderText: root.param.hints[index] ?? ""
            ToolTip.visible: hovered && (root.param.names[index] ?? "") !== ""
            ToolTip.text: root.param.names[index] ?? ""
            onEditingFinished: root.param.commit(index, text)
        }
    }

    // ── 选择族 ──
    ComboBox {
        visible: root.param.kind === "choice"
        Layout.fillWidth: true
        model: visible ? root.param.options : []
        currentIndex: visible ? root.param.index : -1
        onActivated: (i) => root.param.select(i)
        ToolTip.visible: hovered && (root.param.tip ?? "") !== ""
        ToolTip.text: root.param.tip ?? ""
    }

    // ── 布尔族：文字就是 label ──
    CheckBox {
        visible: root.param.kind === "bool"
        Layout.fillWidth: true
        text: visible ? root.param.label : ""
        checked: visible ? root.param.checked : false
        onToggled: root.param.toggle(checked)
    }

    // ── 单值滑块（整数档与实数档同一形）──
    RowLayout {
        visible: root.param.kind === "slider"
        Layout.fillWidth: true
        spacing: 6
        Slider {
            Layout.fillWidth: true
            from: root.param.kind === "slider" ? root.param.minimum : 0
            to: root.param.kind === "slider" ? root.param.maximum : 1
            stepSize: root.param.kind === "slider" ? root.param.stepSize : 1
            snapMode: Slider.SnapAlways
            value: root.param.kind === "slider" ? root.param.value : 0
            onMoved: root.param.slide(value)
        }
        Label {
            // 读数由参数对象格式化（整数档不留小数、0.1 步长留一位）——界面不猜
            text: root.param.kind === "slider" ? root.param.valueText : ""
            horizontalAlignment: Text.AlignRight
            Layout.preferredWidth: 46
            font.family: "Consolas"
        }
    }

    // ── 双头滑块（Widgets 时代要自己手搓 RangeSlider，Quick Controls 自带）──
    RowLayout {
        visible: root.param.kind === "range-slider"
        Layout.fillWidth: true
        spacing: 6
        RangeSlider {
            Layout.fillWidth: true
            from: root.param.kind === "range-slider" ? root.param.minimum : 0
            to: root.param.kind === "range-slider" ? root.param.maximum : 1
            stepSize: 1
            snapMode: RangeSlider.SnapAlways
            first.value: root.param.kind === "range-slider" ? root.param.lowerValue : 0
            second.value: root.param.kind === "range-slider" ? root.param.upperValue : 1
            first.onMoved: root.param.slide(Math.round(first.value), Math.round(second.value))
            second.onMoved: root.param.slide(Math.round(first.value), Math.round(second.value))
        }
        Label {
            text: root.param.kind === "range-slider"
                  ? root.param.lowerValue + "~" + root.param.upperValue : ""
            horizontalAlignment: Text.AlignRight
            Layout.preferredWidth: 80
            font.family: "Consolas"
        }
    }
}
