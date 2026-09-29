// ValueField —— 输入框族的公共壳。C++ 参数对象（Params/ParamForLineEdit.h）的 QML 替身。
//
// ============================================================
// **核心语义（2026-09-29 用户定，第二版把第一版整层削掉了）**
//
//   `editingFinished` == **一个新的合法值出现了**。
//
// 就这一句。TextField 只在 `acceptableInput` 为真时才发这一口 —— 那不是"残废"，那正是
// 我们要的判据。旧形制里这层意思是**参数对象**给的：QLineEdit 发原始的 editingFinished，
// 参数对象 `fromString` 检查一遍，过了才发自己的 skinChanged 说"新合法值来了"。
// 而为了让那一口**无条件**发，旧代码还专门写了 `LenientValidator` 把 Intermediate 篡改成
// Acceptable（见其头注原话）。
// **校验器把这件事直接做完之后，中间那一整层就该消失** —— 参数对象、宽松校验器、
// 提交期的二次检查，三样一起删。
//
// 于是本族的分工只剩两件：
//   · **校验** ⇒ 全在 `validator`。范围、格式、小数位、IPv4 每段 ≤255 —— 能用校验器表达的
//     一律交给它，本族**一个判断都不写**。范围的两个数从 C++ 的 CONSTANT 属性流下来，一份账。
//   · **转换** ⇒ `parseText`，把已经合法的文本变成值。那是取值，不是校验，没有失败支。
//
// **严格正则照样打得出来**：QRegularExpressionValidator 对"还能续成合法串"的半截输入返
// Intermediate，Intermediate 允许留在框里、只是不算 acceptable。所以 `192.168.` 打得出、
// 但不会被当成一个合法值提交。旧代码的 LenientValidator 反过来正是这条的证据。
//
// **值住哪儿，判据是寿命不是读写**（同日修正案）：
//   · 页面重建后**该还在**的（连接参数、安装标定、任务设置、落盘目录）⇒ 住 C++，本件绑它；
//   · **一次性动作的入参**（前往某角、扇扫起止角）⇒ 就住本件自己，点按钮时当实参递下去。
// 从前拿"官邸要读它"当理由说值必须在 C++ —— 那是**反摸**，与本仓 09-27 判例相悖，已撤回。
//
// **text 绝不用声明式绑定**（本仓第五次栽在这条上：滑块 value / ComboBox currentIndex /
// 窗口 x·y / ToolTip.visible / 这里）——**凡是 Qt 或用户自己也会写的量都不能绑**：用户一打字，
// TextField 就把 text 当赋值、绑定当场断掉，此后程序改值界面再也不跟。
// 故 text 一律**命令式**地写，共四处，各管一种局面：出生 / value 变了 / 提交完归一 /
// 半截输入下失焦。
//
// **半截输入必须拉回来，而且两条退出路都要管**：用户敲了 `192.168.` 就走，editingFinished
// 不会发（它只认合法值），框里那串半截货没人管、而 value 还是旧的 —— **显示与事实分叉**。
// 退出编辑有**两条**路：失焦、回车。第一版只挡了失焦，实测（用户 2026-09-29）于是出现
// **"清空后点走会还原，清空后回车不会"** —— 同一件事，走哪条门结局不同，正是最容易被当成
// 玄学的那类 bug。两条都挡，口径完全一致。
// 这是**显示卫生，不是校验** —— 别再把它和校验混在一起（第一版就混了，于是多造了一个
// rejected 信号和一套自查，全是多余的）。
//
// **回车那一口的写法**：合格就把事件交回 TextField（由它去发 editingFinished），不合格才
// 自己还原。**两种顺序都对** —— 若本口先跑，不合格时 TextField 本来就不会做事；若 TextField
// 先跑，合格那支它已经发过 editingFinished 了。故不必关心谁先谁后。
//
// **打字期不拦越界是有意的**（实测：IntValidator(0,65535) 让 99999 打得进去）：越界但位数
// 相同的串是 Intermediate，而 **Intermediate 必须打得出来**，否则改数字会变成酷刑。
// 拦截发生在提交那一刻，不在按键那一刻。
//
// **使用方的信号处理器要写成函数形式**（弃用警告）：
//     onCommitted: function (newValue) { device.foo = newValue }
// ============================================================
import QtQuick
import QtQuick.Controls

TextField {
    id: field

    // 当前值。**唯一事实源**——界面只读它，不自己攒一份。
    property var value
    // 把**已经合法**的文本转成值。没有失败支——校验归 validator。
    property var parseText: function (s) { return s }
    // 值 → 规范文字。
    property var formatValue: function (v) { return String(v) }

    // **新的合法值出现了。** 使用方接这一口去写 C++ 属性，或自己收下。
    signal committed(var newValue)

    selectByMouse: true
    horizontalAlignment: TextInput.AlignLeft

    // 退出编辑的两条路共用一套"显示拉回真值"。合格时无条件重写也顺带做了归一。
    function restore() { field.text = field.formatValue(field.value) }

    onEditingFinished: {
        field.committed(field.parseText(field.text))
        // 归一：committed 是同步的，此刻 value 已是最终值（可能被那头钳过）。
        // 顺带把 "45.2" 写成 "45.20"、"AA:BB:…" 写成 "AA-BB-…"。
        field.text = field.formatValue(field.value)
    }

    // 显示卫生（路一）：失焦。
    // **带 !acceptableInput 这一项非加不可**：合格时这一口与 editingFinished 谁先谁后不定，
    // 先跑就会在提交之前把用户刚敲的文本覆盖掉。限定成"只管不合格的"，两者便不可能打架。
    onActiveFocusChanged: if (!field.activeFocus && !field.acceptableInput) field.restore()

    // 显示卫生（路二）：回车 / 小键盘回车。合格就让开，由 TextField 去发 editingFinished。
    Keys.onReturnPressed: function (event) { field.onKeyFinish(event) }
    Keys.onEnterPressed: function (event) { field.onKeyFinish(event) }
    function onKeyFinish(event) {
        if (field.acceptableInput) {
            event.accepted = false // 让开：提交归 editingFinished 那一口，此处不重复
            return
        }
        event.accepted = true
        field.restore()
    }

    onValueChanged: if (!field.activeFocus) field.text = field.formatValue(field.value)
    Component.onCompleted: field.text = field.formatValue(field.value)
}
