// IPv4Field —— IPv4 地址输入框。IPv4ParamForLineEdit 的对应物。
// **值是字符串**：IPv4 那个 C++ 值类不下放到 QML —— 官邸的 setter 收 QString 自己解析，
// 解不出就返回 false。少一份跨语言的类型登记，也少一条"两边各有一份解析"的账。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root

    placeholderText: "A.B.C.D"
    // 打字期允许半截："192." / "192.168" / "192.168.1." 都得打得出来。
    validator: RegularExpressionValidator { regularExpression: /^(\d{0,3}\.){0,3}\d{0,3}$/ }

    formatValue: function (v) { return v === undefined ? "" : String(v) }
    // **这一步没法交给校验器**：正则写不出"每段 ≤ 255"，所以提交期必须自己再查一遍。
    // 这是正则的固有边界，不是 Qt 的毛病——整数 / 实数那两件就完全不必这样（见 IntField）。
    parseText: function (s) {
        const t = s.trim()
        if (!/^\d{1,3}(\.\d{1,3}){3}$/.test(t))
            return { ok: false, value: undefined }
        // 正则管不了"每段 ≤ 255"，逐段查（255 这个数是 IPv4 自身的定义，不是业务常量）。
        const parts = t.split(".")
        for (let i = 0; i < 4; ++i)
            if (parseInt(parts[i], 10) > 255)
                return { ok: false, value: undefined }
        return { ok: true, value: parts.map(function (p) { return String(parseInt(p, 10)) }).join(".") }
    }
}
