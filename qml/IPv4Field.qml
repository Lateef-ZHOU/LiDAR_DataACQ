// IPv4Field —— IPv4 地址输入框。IPv4ParamForLineEdit 的对应物。
//
// **正则是严格的，「每段 ≤255」由它自己表达**——第一版以为正则写不出这一条、在提交期
// 补了一次自查，那是多余的。严格正则照样打得出半截（Intermediate 允许留在框里），
// 所以既不必宽松、也不必补查。**本件零判断。**
//
// **值是字符串**：IPv4 那个 C++ 值类不下放到 QML —— 官邸的 setter 收 QString 自己解析。
// 少一份跨语言的类型登记，也少一条"两边各有一份解析"的账。
// 副作用：不收前导零（"192.168.006.010" 打不出来），比旧版严，可以接受。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root

    placeholderText: "A.B.C.D"
    // **必须写成 /…/ 字面量，不能拿字符串拼**（2026-09-29 探针实测）：
    // QML 里 `"(\d)"` 这样的字符串经过属性赋值后反斜杠会被吃掉，拼出来的正则 source 变成
    // `(25[0-5]|2[0-4]d|1dd|...)` —— 每一段都退化成"必须跟个字母 d"，于是 192.168.1.1 判不合格，
    // 而 256.1.1.1 也判不合格 ⇒ **看起来还在工作**，只有合法输入被误杀。重复一遍四段有点长，
    // 但这是唯一可靠的写法。
    validator: RegularExpressionValidator {
        regularExpression: /^(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}$/
    }

    formatValue: function (v) { return v === undefined ? "" : String(v) }
    parseText: function (s) { return s.trim() }
}
