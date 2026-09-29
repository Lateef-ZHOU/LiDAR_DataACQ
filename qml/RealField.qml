// RealField —— 实数输入框。DoubleParamForLineEdit 的对应物。
// 显示位数由 decimals 决定（C++ 那版写死两位；这里开成参数，角度两位、速度一位各取所需）。
//
// **范围与小数位全交给 DoubleValidator，本件一个数都不维护**（理由同 IntField）。
// **locale 钉成 "C"**：不钉的话小数分隔符跟系统区域走，某些区域只认逗号——那是个会在
// 别人机器上才现形的坑，不留。
// **notation 钉成 StandardNotation**：不收 1e3 那种写法，与 C++ 那版的正则一致。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root
    property real minimum: 0
    property real maximum: 100
    property int decimals: 2

    placeholderText: "[" + root.minimum.toFixed(root.decimals) + ", " + root.maximum.toFixed(root.decimals) + "]"
    validator: DoubleValidator {
        bottom: root.minimum
        top: root.maximum
        decimals: root.decimals
        notation: DoubleValidator.StandardNotation
        locale: "C"
    }

    formatValue: function (v) { return (v === undefined ? root.minimum : v).toFixed(root.decimals) }
    parseText: function (s) { return { ok: true, value: parseFloat(s) } }
}
