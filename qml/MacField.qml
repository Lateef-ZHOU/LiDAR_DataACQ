// MacField —— MAC 地址输入框。MACParamForLineEdit 的对应物。
// 值是字符串，理由同 IPv4Field。冒号与连字符都收，规范化成连字符大写。
import QtQuick
import QtQuick.Controls

ValueField {
    id: root

    placeholderText: "AA-BB-CC-DD-EE-FF"
    // 打字期允许半截，分隔符两种都放行。
    validator: RegularExpressionValidator { regularExpression: /^[0-9A-Fa-f]{0,2}([:\-][0-9A-Fa-f]{0,2}){0,5}$/ }

    formatValue: function (v) { return v === undefined ? "" : String(v) }
    parseText: function (s) {
        const t = s.trim()
        if (!/^[0-9A-Fa-f]{2}([:\-][0-9A-Fa-f]{2}){5}$/.test(t))
            return { ok: false, value: undefined }
        return { ok: true, value: t.replace(/:/g, "-").toUpperCase() }
    }
}
