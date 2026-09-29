// IntField —— 整数输入框。IntParamForLineEdit 的对应物。
// 范围由使用方给（常量从 C++ 以 CONSTANT 属性流下来，别把宪法里的数字抄进 .qml）。
//
// **范围全交给 IntValidator，本件一个数都不维护**（2026-09-29 实测：acceptableInput 对
// 越界 / 非数字 / 带空格一律判 false，见 ValueField.qml 头注）。本件的 parseText 因此
// 退化成**纯转换**——那不是校验，是取值。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root
    property int minimum: 0
    property int maximum: 65535

    placeholderText: "[" + root.minimum + ", " + root.maximum + "]"
    validator: IntValidator { bottom: root.minimum; top: root.maximum }

    formatValue: function (v) { return String(v === undefined ? root.minimum : v) }
    parseText: function (s) { return { ok: true, value: parseInt(s, 10) } }
}
