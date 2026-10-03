// CollectionTab —— 合集栏上的一个标签：状态点 + 名称 + 副标题（链路），可选中。
//
// 观感：选中 = 底色 + 细边 + 名称加粗；悬停 = 一层浅底；状态点按状态词取色。
// **状态词与悬停提示都来自 C++**（Workbench::statuses，词表见 Workbench.qml 头注），本件只按词取色、
// 不自己拼——"谁在占用"那行字的事实源只有 DeviceBase::status 一处。
import QtQuick
import QtQuick.Controls
import Lidar

Rectangle {
    id: tab

    required property string name
    required property string subtitle
    required property var status // {state, tip}，见 Workbench.qml 头注
    property bool current: false

    signal clicked

    // 宽：内容加左右留白，但不窄于 160（短名字的标签也要像个标签）。
    implicitWidth: Math.max(160, content.x + content.implicitWidth + 8)
    implicitHeight: nameText.implicitHeight + subText.implicitHeight + 14
    radius: 6
    color: tab.current ? palette.base : hover.hovered ? palette.midlight : "transparent"
    border.color: tab.current ? palette.mid : "transparent"
    border.width: 1

    Row {
        id: content
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        // 状态点：任务运行中任务色；设备被占用青、已连接绿、未连接灰（占用者名字在悬停提示里）。三个色取 Theme 单例。
        Rectangle {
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
            spacing: 1

            Text {
                id: nameText
                text: tab.name
                font.bold: tab.current
                color: palette.windowText
            }
            Text {
                id: subText
                text: tab.subtitle
                font.pointSize: 9
                color: palette.placeholderText
            }
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: tab.clicked() }

    // **自家一个 ToolTip 实例，不走附加属性**：附加属性背后那只 ToolTip 是全局共享的，实机上
    // 气泡会赖在屏幕上不走（病根没有查清，见 ChoiceField.qml 那段）；各用各的实例之后正常。
    ToolTip {
        delay: 400
        timeout: -1
        visible: hover.hovered
        text: tab.status.tip
    }
}
