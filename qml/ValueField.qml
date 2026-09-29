// ValueField —— 输入框族的公共壳。C++ 参数对象（Params/ParamForLineEdit.h）的 QML 替身。
//
// ============================================================
// **为什么要有这一族**（2026-09-29 用户定）
//
// 旧形制是：一个参数 = 一个 C++ QObject，它经 skin 契约（kind / texts / hints / commit）
// 告诉 QML 该画什么。那是**让 C++ 反过来主导 UI 的形状** —— 正是要根除的方向：
//   · QML 认识 C++，**C++ 不认识 QML**；
//   · C++ 交的是**数据与常量**（属性 / 信号 / Q_INVOKABLE），不是"画成什么样"。
// 摊平之后，一个参数就是一个普通属性，一个输入框就是一个普通 TextField。
//
// **值住哪儿，判据是寿命不是读写**（同日修正案）：
//   · 页面重建后**该还在**的（连接参数、安装标定、任务设置、落盘目录）⇒ 住 C++，本件绑它；
//   · **一次性动作的入参**（前往某角、扇扫起止角）⇒ 就住本件自己，点按钮时当实参递下去。
// 从前拿"官邸要读它"当理由说值必须在 C++ —— 那是**反摸**，与本仓 09-27 的判例相悖，已撤回。
//
// **两段式校验，照搬 C++ 那一版**（LenientValidator 的用意）：
//   ① 打字期：宽松正则只拦"绝不可能对"的字符，半截输入（"192.168." / "-"）必须打得出来；
//   ② 提交期（editingFinished）：真解析 + 查范围，不过关就**复原**。
// 正则用 QML 的 RegularExpressionValidator，吃 JS 正则字面量，与 QRegularExpression 同语法。
//
// **text 绝不用声明式绑定**（本仓第五次栽在这条上：滑块 value / ComboBox currentIndex /
// 窗口 x·y / ToolTip.visible / 这里）——**凡是 Qt 或用户自己也会写的量都不能绑**：用户一打字，
// TextField 就把 text 当赋值、绑定当场断掉，此后程序改值界面再也不跟。
// 故 text 一律**命令式**地写：出生时、value 变时（不在编辑中才写）、每次提交完。
//
// **"免疫要喊一声"原样保留**：提交完**无条件**把 text 重写成 format(value)。
// 于是三种结局都收口 —— 被拒 ⇒ 复原；被钳 ⇒ 显示钳后的值；原样接受 ⇒ 归一成规范写法。
// ============================================================
import QtQuick
import QtQuick.Controls

TextField {
    id: field

    // 当前值。**唯一事实源**——界面只读它，不自己攒一份。
    property var value
    // 解析一次输入：返回 { ok: bool, value: var }。派生件填。
    property var parseText: function (s) { return { ok: false, value: undefined } }
    // 值 → 规范文字。派生件填。
    property var formatValue: function (v) { return String(v) }

    // 提交成功：带上解析出来的新值。使用方接这一口去写 C++ 属性，或自己收下。
    signal committed(var newValue)
    // 提交被拒：带上那串没过关的原文，交给使用方决定要不要记一条日志。
    // **本件自己不喊话**——按"UI 不做交互门控"，说什么、说不说是设备那头的事。
    signal rejected(string input)

    selectByMouse: true
    horizontalAlignment: TextInput.AlignLeft

    onEditingFinished: {
        const r = field.parseText(field.text)
        if (r.ok)
            field.committed(r.value)
        else
            field.rejected(field.text)
        // 无条件重写：见头注"免疫要喊一声"。此刻 value 已被 committed 的接收方更新过
        // （信号是同步的），所以这一行拿到的就是最终值。
        field.text = field.formatValue(field.value)
    }

    onValueChanged: if (!field.activeFocus) field.text = field.formatValue(field.value)
    Component.onCompleted: field.text = field.formatValue(field.value)
}
