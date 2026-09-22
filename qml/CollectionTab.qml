// CollectionTab —— 合集栏上的一个标签：状态点 + 名称 + 副标题（链路），可选中。
// Workbench/CollectionBar.h 里那个 `CollectionTab : QAbstractButton` 的对应物（2026-09-22 迁 QML）。
//
// 观感照搬 Widgets 版：选中 = 底色 + 细边 + 名称加粗；悬停 = 一层浅底；状态点四色。
// **状态点的四色与那行悬停提示都来自 C++**（Workbench::statuses），本件不自己拼——
// "谁在占用"那行字的事实源只有 DeviceBase::status 一处。
import QtQuick
import QtQuick.Controls

Rectangle {
    id: tab

    required property string name
    required property string sub
    required property var status // {state: "running"|"locked"|"open"|"off", tip: "…"}
    property bool current: false

    signal clicked

    implicitWidth: Math.max(160, 38 + Math.max(nameText.implicitWidth, subText.implicitWidth))
    implicitHeight: nameText.implicitHeight + subText.implicitHeight + 14
    radius: 6
    color: tab.current ? palette.base : hover.hovered ? palette.midlight : "transparent"
    border.color: tab.current ? palette.mid : "transparent"
    border.width: 1

    // 状态点：任务运行中琥珀；设备被占用青、已连接绿、未连接灰（占用者名字在悬停提示里）
    Rectangle {
        x: 12
        width: 8
        height: 8
        radius: 4
        anchors.verticalCenter: parent.verticalCenter
        color: tab.status.state === "running" ? "#9A5B13"
             : tab.status.state === "locked"  ? "#0B7A83"
             : tab.status.state === "open"    ? "#2B8653"
                                              : palette.mid
    }

    Column {
        x: 30
        anchors.verticalCenter: parent.verticalCenter
        spacing: 1

        Text {
            id: nameText
            text: tab.name
            font.bold: tab.current
            color: palette.windowText
        }
        Text {
            id: subText
            text: tab.sub
            font.pointSize: 9
            color: palette.placeholderText
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: tab.clicked() }

    // **自家一个 ToolTip 实例，不走附加属性**：理由与 ParamRow.qml 里那段同源——
    // 附加属性背后那个 ToolTip 是全局共享的，别处一显示就把这边的绑定打断，
    // 断了之后鼠标移开没人来收，气泡会赖在屏幕上。
    ToolTip {
        delay: 400
        timeout: -1
        visible: tab.visible && hover.hovered && text !== ""
        text: tab.status.tip ?? ""
    }
}
