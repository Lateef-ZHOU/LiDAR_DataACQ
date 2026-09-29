// IntField —— 整数输入框。IntParamForLineEdit 的对应物。
// 范围由使用方给（常量从 C++ 以 CONSTANT 属性流下来，别把宪法里的数字抄进 .qml）。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root
    property int minimum: 0
    property int maximum: 65535

    placeholderText: "[" + root.minimum + ", " + root.maximum + "]"
    // 打字期只拦"绝不可能对"的字符；负号只在下限为负时放行（与 C++ 那版一致）。
    validator: RegularExpressionValidator {
        regularExpression: root.minimum < 0 ? /^-?\d{0,10}$/ : /^\d{0,10}$/
    }

    formatValue: function (v) { return String(v === undefined ? root.minimum : v) }
    parseText: function (s) {
        // parseInt 会吞掉尾巴（"12ab" → 12），故先用严格正则把整串卡死。
        if (!/^-?\d+$/.test(s.trim()))
            return { ok: false, value: undefined }
        const n = parseInt(s, 10)
        return (n >= root.minimum && n <= root.maximum) ? { ok: true, value: n }
                                                        : { ok: false, value: undefined }
    }
}
