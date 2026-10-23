pragma ComponentBehavior: Bound
import QtQuick

// 设备 QML 公共页：只组织内容，不持有或借出 C++ 后端。
ModulePage {
    id: root
    readonly property string kind: "device"
    required property var connectionTemplate
    required property var controlTemplates
    mainMinWidth: 480
    mainMargin: 0
    logSource: root
    sectionTemplates: [connectionTemplate, ...controlTemplates]
    signal logMessage(string text)
}
