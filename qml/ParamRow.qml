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

GridLayout {
    id: root
    required property var param
    // **一行还是两行由调用方定**：提示词在左（默认，表单形）或在上（并排挤两三个参数时，
    // 见 ParamStrip.qml）。两种摆法共用下面**同一套 kind 分支**——分支只写一遍。
    property bool labelAbove: false
    property int labelWidth: 120
    // 提示词默认就是参数自报的那个。**只在"同一个参数在不同形状下叫法不同"时才覆写**
    // （任务页单轴时第一个方位角不叫"方位角 1"）——那是行为不是摆放，故开在皮这一层，
    // 而不是去改参数对象身上那份恒定的 label。
    property string labelText: root.param.label ?? ""

    columns: labelAbove ? 1 : 2
    columnSpacing: 8
    rowSpacing: 2
    Layout.fillWidth: true

    // ── 提示气泡：**各自一个实例，不走附加属性那一套** ────────────────────────────
    // `ToolTip.visible: hovered` 是 Qt 文档给的写法，但附加属性背后那个 ToolTip 是**全局共享**的
    // ——别处一显示就往这边的 visible 上写一笔，**声明式绑定当场断掉**；断了之后鼠标移开再没人来收，
    // 气泡就赖在屏幕上不走，只有点一下别处才关（ToolTip 是 Popup，press-outside 才是它自己的关法）。
    // 用户 2026-09-22 报的正是这个：「Hover 期间没响应鼠标进入和离开，必须在外部点一下才消失」。
    //
    // 各自一个实例就没人来抢，绑定终身有效；`timeout: -1` 让它只听绑定的、不自己定时关
    //（定时关那一下同样是往 visible 上写，一样会打断绑定）。
    //
    // **同一条教训的第四次**：滑块 value / ComboBox currentIndex / 窗口 x·y / 这里——
    // **凡是 Qt 自己也会写的量，都不能用声明式绑定**。
    component Hint: ToolTip {
        delay: 400
        timeout: -1
    }

    // 左栏 / 上方的提示词（勾选框没有——文字长在它自己身上）
    Label {
        id: nameLabel
        visible: root.param.kind !== "bool"
        text: root.labelText
        // 不加粗：并排摆时分组小标题才是粗的，提示词再粗一层级就分不出来了
        Layout.preferredWidth: root.labelAbove ? -1 : root.labelWidth
        Layout.fillWidth: root.labelAbove
        Layout.alignment: root.labelAbove ? Qt.AlignLeft : Qt.AlignVCenter
        elide: Text.ElideRight
        HoverHandler { id: hovered }
        // **`nameLabel.visible &&` 那一项非加不可**：页面栈里非当前的那几页是藏起来的，而它们
        // 里头的控件若在藏起来之前恰好被鼠标扫过，hover 就**再也收不到离开事件**——气泡挂在窗口的
        // overlay 上，于是一直赖着不走。`Item.visible` 是**实效可见性**，祖先藏了它就是假，正好收口。
        Hint {
            visible: nameLabel.visible && hovered.hovered && nameLabel.truncated
            text: nameLabel.text
        }
    }

    // 编辑区：底下那几支只有一支可见，RowLayout 会跳过不可见的，故它们共用这一格
    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        // ── 文本族：一到两个输入框并排 ──
        Repeater {
            model: root.param.kind === "text" ? root.param.texts.length : 0
            delegate: TextField {
                id: field
                required property int index
                Layout.fillWidth: true
                Layout.preferredWidth: 80 // 等宽平分只要求各列**彼此相等**，不要求谎称只要 10 像素——虚报会让上层算出的最小宽度偏小
                text: root.param.texts[index]
                placeholderText: root.param.hints[index] ?? ""
                onEditingFinished: root.param.commit(index, text)
                Hint {
                    visible: field.visible && field.hovered && text !== ""
                    text: root.param.names[field.index] ?? ""
                }
            }
        }

        // ── 选择族 ──
        ComboBox {
            id: choiceBox
            visible: root.param.kind === "choice"
            Layout.fillWidth: true
            model: visible ? root.param.options : []
            currentIndex: visible ? root.param.index : -1
            onActivated: (i) => root.param.select(i)
            Hint {
                visible: choiceBox.visible && choiceBox.hovered && text !== ""
                text: root.param.tip ?? ""
            }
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
        //
        // **不给 stepSize**（2026-09-21 用户：两个云台的滑块长得不一样）：FluentWinUI3 只要 stepSize
        // 非零就在轨道上下各画一排刻度（`__isDiscrete = stepSize >= EPSILON`，画 floor(steps)+1 个）——
        // 视强 62 格画得密密麻麻，铭辰 400 格糊成两条实线，观感对不上。
        // **对齐改由参数对象做**（它本来就按步长取整），拖动时把吸附后的值写回滑块，视觉上照样一格一格走。
        //
        // 另：滑块的 value **不能用声明式绑定**——用户一拖，Qt 就把 value 当成赋值、绑定当场断掉，
        // 此后程序改值界面再也不跟。故出生时赋一次、此后接 skinChanged 手动同步（按住时不同步，免得跟手抖）。
        RowLayout {
            visible: root.param.kind === "slider"
            Layout.fillWidth: true
            spacing: 6
            Slider {
                id: single
                Layout.fillWidth: true
                from: root.param.kind === "slider" ? root.param.minimum : 0
                to: root.param.kind === "slider" ? root.param.maximum : 1
                onMoved: {
                    root.param.slide(value)
                    value = root.param.value // 吸附回格点
                }
                Component.onCompleted: if (root.param.kind === "slider") value = root.param.value
                Connections {
                    target: root.param
                    function onSkinChanged() {
                        if (!single.pressed && root.param.kind === "slider")
                            single.value = root.param.value
                    }
                }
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
        // 不给 stepSize 的理由同上；两头各自吸附回格点。
        RowLayout {
            visible: root.param.kind === "range-slider"
            Layout.fillWidth: true
            spacing: 6
            RangeSlider {
                id: pair
                Layout.fillWidth: true
                from: root.param.kind === "range-slider" ? root.param.minimum : 0
                to: root.param.kind === "range-slider" ? root.param.maximum : 1
                first.onMoved: {
                    root.param.slide(Math.round(first.value), Math.round(second.value))
                    pair.sync()
                }
                second.onMoved: {
                    root.param.slide(Math.round(first.value), Math.round(second.value))
                    pair.sync()
                }
                function sync() {
                    first.value = root.param.lowerValue
                    second.value = root.param.upperValue
                }
                Component.onCompleted: if (root.param.kind === "range-slider") sync()
                Connections {
                    target: root.param
                    function onSkinChanged() {
                        if (!pair.first.pressed && !pair.second.pressed && root.param.kind === "range-slider")
                            pair.sync()
                    }
                }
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
}
