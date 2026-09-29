// RealField —— 实数输入框。DoubleParamForLineEdit 的对应物。
// 显示位数由 decimals 决定（C++ 那版写死两位；这里开成参数，角度两位、速度一位各取所需）。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root
    property real minimum: 0
    property real maximum: 100
    property int decimals: 2

    placeholderText: "[" + root.minimum.toFixed(root.decimals) + ", " + root.maximum.toFixed(root.decimals) + "]"
    validator: RegularExpressionValidator {
        regularExpression: root.minimum < 0 ? /^-?\d{0,6}(\.\d{0,4})?$/ : /^\d{0,6}(\.\d{0,4})?$/
    }

    formatValue: function (v) { return (v === undefined ? root.minimum : v).toFixed(root.decimals) }
    parseText: function (s) {
        if (!/^-?\d+(\.\d+)?$/.test(s.trim()))
            return { ok: false, value: undefined }
        const x = parseFloat(s)
        return (x >= root.minimum && x <= root.maximum) ? { ok: true, value: x }
                                                        : { ok: false, value: undefined }
    }
}
