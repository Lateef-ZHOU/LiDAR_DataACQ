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
// **校验分两层，但两层的分工按"校验器表达得了吗"来切**（2026-09-29 实测定案）：
//   ① 校验器管得了的 ⇒ **全交给它，我们一个数都不维护**。实测 Qt 6.11 的
//      `acceptableInput` 是可信的：IntValidator(10..200) 判 201/999/-5/"12ab"/" 15 " 全 false；
//      DoubleValidator(-2..92, decimals:2) 判 92.01/93/-3/1.234/1e3/abc 全 false。
//      「QValidator 残废」那个印象说的是 `validate()` 返 Intermediate（所以**打得出来**），
//      与 `acceptableInput` 准不准是两件事，别混。
//   ② 校验器表达不了的 ⇒ 落 parseText。正则写不出"IPv4 每段 ≤ 255"，那一步只能自己查；
//      这是正则的固有边界，不是 Qt 的毛病。
//
// **不能用 editingFinished**（实测，这是本轮最值钱的一条）：
//   它被 `acceptableInput` **门控**着 —— 输入不合格时**根本不发**，连焦点移走都不发
//   （实测：合格 150 焦点移走→发；越界 999→不发；不完整 "1"→不发）。`accepted` 同理。
//   只靠它，坏文本会留在框里、value 还是旧的、**没有任何一口会响** —— 静默分叉。
//   故本件自己盯**失去焦点**与**回车**两处，把提交时机从"合格才有"改回"总是有"。
//   **判例：凡是被合法性门控的信号，都不能拿来做"不合法时要做的事"。**
//
// **text 绝不用声明式绑定**（本仓第五次栽在这条上：滑块 value / ComboBox currentIndex /
// 窗口 x·y / ToolTip.visible / 这里）——**凡是 Qt 或用户自己也会写的量都不能绑**：用户一打字，
// TextField 就把 text 当赋值、绑定当场断掉，此后程序改值界面再也不跟。
// 故 text 一律**命令式**地写：出生时、value 变时（不在编辑中才写）、每次提交完。
//
// **"免疫要喊一声"原样保留**：提交完**无条件**把 text 重写成 format(value)。
// 于是三种结局都收口 —— 被拒 ⇒ 复原；被钳 ⇒ 显示钳后的值；原样接受 ⇒ 归一成规范写法。
//
// **使用方的信号处理器要写成函数形式**（探针报的弃用警告）：
//     onCommitted: function (newValue) { device.foo = newValue }
//     onRejected:  function (input)    { ... }
// 老式的"参数直接注入处理器作用域"已弃用，每发一次信号就打一条警告。
//
// ── 实测（2026-09-29，scratchpad/probe，Qt 6.11.2）───────────────────────────────
//   IntField(10..200)：150 收下 ｜ 999 拒收复原 ｜ 1 拒收复原
//   RealField(-2..92, decimals:2)：45.25 收下 ｜ 93 越界拒收 ｜ 1.234 小数位超拒收
//   IPv4Field：10.0.0.7 收下 ｜ 999.1.1.1 拒收 ｜ 192.168. 拒收
//   九例全中，**整数 / 实数两件一个范围数都不维护**。
//   **未验**：失去焦点与回车这两条触发路 —— 无头环境里窗口拿不到焦点，`forceActiveFocus`
//   不产生焦点变更，探针只能直接调 commit()。这两条要在真程序里看。
// ============================================================
import QtQuick
import QtQuick.Controls

TextField {
    id: field

    // 当前值。**唯一事实源**——界面只读它，不自己攒一份。
    property var value
    // 把**已经过了校验器**的文本转成值：返回 { ok: bool, value: var }。派生件填。
    // 整数 / 实数派生件这里只做**纯转换**（范围归校验器），IPv4 / MAC 才在这里补那一步查。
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

    // 一次提交。**两道关**：先问校验器（范围 / 格式 / 小数位都归它），再问 parseText
    // （只有校验器表达不了的那一步才在这儿）。
    function commit() {
        if (!field.acceptableInput) {
            field.rejected(field.text)
        } else {
            const r = field.parseText(field.text)
            if (r.ok)
                field.committed(r.value)
            else
                field.rejected(field.text)
        }
        // 无条件重写：见头注"免疫要喊一声"。此刻 value 已被 committed 的接收方更新过
        // （信号是同步的），所以这一行拿到的就是最终值。
        field.text = field.formatValue(field.value)
    }

    // 提交的两个时机，都**绕开** editingFinished / accepted（它们被合法性门控，见头注）。
    onActiveFocusChanged: if (!field.activeFocus) field.commit()
    Keys.onReturnPressed: field.commit()
    Keys.onEnterPressed: field.commit()

    onValueChanged: if (!field.activeFocus) field.text = field.formatValue(field.value)
    Component.onCompleted: field.text = field.formatValue(field.value)
}
