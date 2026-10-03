// CollectionTab —— 合集栏上的一个标签：状态点 + 名称 + 副标题（链路），可选中。
//
// 观感：选中 = 底色 + 细边 + 名称加粗；悬停 = 一层浅底；状态点四色。
// **状态点的四色与那行悬停提示都来自 C++**（Workbench::statuses），本件不自己拼——
// "谁在占用"那行字的事实源只有 DeviceBase::status 一处。
import QtQuick
import QtQuick.Controls
import Lidar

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

    // 状态点：任务运行中任务色；设备被占用青、已连接绿、未连接灰（占用者名字在悬停提示里）。三个色取 Theme 单例。
    Rectangle {
        x: 12
        width: 8
        height: 8
        radius: 4
        anchors.verticalCenter: parent.verticalCenter
        color: tab.status.state === "running" ? Theme.task
             : tab.status.state === "locked"  ? Theme.locked
             : tab.status.state === "open"    ? Theme.open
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

    // **自家一个 ToolTip 实例，不走附加属性**：附加属性背后那只 ToolTip 是全局共享的，实机上
    // 气泡会赖在屏幕上不走（病根没有查清，见 ChoiceField.qml 那段）；各用各的实例之后正常。
    ToolTip {
        delay: 400
        timeout: -1
        visible: tab.visible && hover.hovered && text !== ""
        text: tab.status.tip ?? ""
    }
}
