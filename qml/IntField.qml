// IntField —— 整数输入框。IntParamForLineEdit 的对应物。
// **本件零判断**：范围全在 IntValidator 里，两个数从 C++ 的 CONSTANT 属性流下来（一份账）。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root
    property int minimum: 0
    property int maximum: 65535

    placeholderText: "[" + root.minimum + ", " + root.maximum + "]"
    validator: IntValidator { bottom: root.minimum; top: root.maximum }

    formatValue: function (v) { return String(v === undefined ? root.minimum : v) }
    parseText: function (s) { return parseInt(s, 10) }
}
