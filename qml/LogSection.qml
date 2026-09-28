// LogSection —— 右栏最后一块分区：本台设备的日志（只读）。LogPanel + 外面那层
// CollapsibleSection 的 QML 对应物，**与其他分区同层**（2026-09-15 用户裁定，钉右下角那版已否）。
//
// 环只有 50 条，每来一条整份重取（DeviceLog::lines）比维护一个增量模型便宜。
//
// **2026-09-28 用户三条要求**：
//   ① 内容可选中、可复制 —— 从前是 ListView + Text 委托，一个字都选不了。
//      改成**一整块只读 TextArea**（全部行 join 成一段），于是选中可以**跨行**、Ctrl+C 直接走。
//      逐行 TextEdit 也能选，但选不过行界，对日志没用。
//   ② 滚轮看历史 —— Flickable 自带；并且**只在贴底时才自动滚到底**，用户往回翻时不打断他。
//   ③ 最小高度 + 弹簧 —— 见下面的 Layout.fillHeight / minimumHeight：别的分区一收起来，
//      多出来的高度全归日志。
//
// **用 Flickable + TextArea.flickable，不用 ScrollView**（同日第二版，第一版栽了两处）：
//   · 内容短时 ScrollView 把 TextArea 摆到了中间，不是左上；
//   · 它的 contentItem 是内部造的，够不着 ⇒ 无法可靠地把视口按到底，一更新就跳回最上面。
//   这个形制里 contentY 就在手上，两件事各一行。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    required property var log
    title: qsTr("日志")

    // **弹簧**：本分区吃掉右栏剩下的全部高度（右栏那头把内容撑到至少一屏，见 DevicePage.qml）。
    // 自己收起来时不要这份高度——否则会撑出一大块空白的折叠条。
    Layout.fillHeight: root.expanded

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 140 // 最小值：分区全展开、右栏挤满时，日志至少还看得见几行
        implicitHeight: 220       // 自然高度：右栏没有多余空间可分时就是它
        color: palette.base
        border.color: palette.mid
        border.width: 1

        Flickable {
            id: flick
            anchors.fill: parent
            anchors.margins: 4
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            // 贴底 = 用户没有手动往回翻。只有贴底时，新消息才把视口按到底。
            property bool pinned: true
            property bool autoScrolling: false // 自己滚的那一下不算"用户翻页"
            function toBottom() {
                autoScrolling = true
                contentY = Math.max(0, contentHeight - height)
                autoScrolling = false
            }

            TextArea.flickable: TextArea {
                readOnly: true
                selectByMouse: true                  // 可跨行选中，Ctrl+C 直接走
                wrapMode: TextArea.Wrap
                textFormat: TextEdit.PlainText
                verticalAlignment: TextEdit.AlignTop // **写死左上**：上一版就栽在没写这两行
                horizontalAlignment: TextEdit.AlignLeft
                // **不指定等宽**：日志正文是中文，而 Consolas 没有中文字形，一掺中文 Qt 就去
                // 回退表里捞，捞上来的往往正是宋体。这里用界面默认字体（见 qtquickcontrols2.conf）。
                font.pointSize: 9
                color: palette.windowText
                background: null // 边框与底色归外面那个 Rectangle，别画两层
                padding: 0
                text: root.log ? root.log.lines.join("\n") : ""
            }

            // **按到底要等布局**：文字刚换那一刻 contentHeight 还是旧值，当场滚会差一截；
            // 而且 Flickable 在 contentHeight 变小的中间态会把 contentY 夹回 0 —— 那正是
            // 上一版"一更新就跳回最上面"的原因。Qt.callLater 推到本轮布局之后再滚。
            onContentHeightChanged: if (pinned) Qt.callLater(toBottom)
            onHeightChanged: if (pinned) Qt.callLater(toBottom)
            onContentYChanged: if (!autoScrolling) pinned = contentY >= contentHeight - height - 4
            Component.onCompleted: Qt.callLater(toBottom)
        }
    }
}
