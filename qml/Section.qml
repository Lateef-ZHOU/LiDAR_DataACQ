// Section —— 右栏的一块可折叠分区。CollapsibleSection 的 QML 对应物。
//
// 每份「官邸自己的 QML」的根就是它：标题长在 QML 自己身上，C++ 那头只交一个 URL（见
// DeviceBase::sectionUrls）。点标题行收起或展开，收起时标题行留着——看得见"这里有东西"。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Rectangle {
    id: root

    // 官邸的 QML 由 Loader 注入，每块分区都拿得到本台设备
    property var device: null
    property alias title: header.text
    default property alias content: body.data
    property bool expanded: true

    color: palette.base
    border.color: palette.mid
    border.width: 1
    radius: 4
    // **两个方向都要转报**（2026-09-29）：从前只写了高度，宽度一直报 0，于是右栏的
    // ColumnLayout 问下来得到的是 0（探针实测"内容1"），上面只能拿一个写死的栏宽兜底。
    // 加一行之后这条链才真的通到控件：栏 ← 纵向布局 ← 本分区 ← body 里的子布局 ← 控件。
    // +2 是上下 / 左右各 1 的边框（anchors.margins: 1）。
    implicitWidth: column.implicitWidth + 2
    implicitHeight: column.implicitHeight + 2
    Layout.fillWidth: true

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        ItemDelegate {
            id: header
            Layout.fillWidth: true
            font.bold: true
            icon.name: ""
            text: ""
            onClicked: root.expanded = !root.expanded

            // 展开箭头（收起时指右）
            Text {
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: root.expanded ? "▾" : "▸"
                color: palette.windowText
            }
        }

        ColumnLayout {
            id: body
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 8
            Layout.topMargin: 2
            spacing: 6
            visible: root.expanded
        }
    }
}
