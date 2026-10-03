// LogSection —— 右栏最后一块分区：本台设备的日志（只读），**与其他分区同层**（用户定：不钉在
// 右下角）。
//
// 环是有界的（容量见 DeviceLog::kCapacity），每来一条整份重取（DeviceLog::lines）比维护一个增量模型便宜。
//
// **本块不设自己的滚动，高度随内容走**（用户定）：
//   右栏是一列控件在 ScrollView 里顺排，"吃掉剩余高度"的弹簧在可滚的容器里不成立——那要先有
//   "剩余高度"这个量，而可滚的容器里没有。
//   实际要的是**"总能把全部日志显示出来"**，而这不需要任何机关：日志长度**本来就是有界的**
//   （环形缓冲，容量见 DeviceLog::kCapacity），让高度跟着内容走即可。于是本块没有弹簧
//   （Layout.fillHeight）、没有自己的 Flickable / ScrollBar，也没有"视口要贴底"那一整套
//   （pinned / autoScrolling / toBottom）——没有自己的视口，就没有"视口没对齐"这个问题。
//
//   **明码代价**：条目多时本块很长，看最新消息要把右栏拖到底。
//   （把新消息显示在**最上面**就能免掉这一拖 —— `lines` 反序 join 即可，一行的事；
//     但读日志的人习惯自上而下顺着时间读，所以不做。）
//
// 内容是**一整块只读 TextArea**（全部行 join 成一段）：选中可以**跨行**、Ctrl+C 直接走。
// 逐行 TextEdit 也能选，但选不过行界，对日志没用。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    required property var log
    title: qsTr("日志")

    Rectangle {
        Layout.fillWidth: true
        // 高度 = 正文自然高度 + 上下各 4 的内边距。正文的 implicitHeight 由**宽度**与文字量
        // 算出（宽度来自本 Rectangle 的 fillWidth，先于高度定下），故这里没有回环。
        implicitHeight: body.implicitHeight + 8
        color: palette.base
        border.color: palette.mid
        border.width: 1

        TextArea {
            id: body
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 4 }
            readOnly: true
            selectByMouse: true                  // 可跨行选中，Ctrl+C 直接走
            wrapMode: TextArea.Wrap
            textFormat: TextEdit.PlainText
            verticalAlignment: TextEdit.AlignTop // 写死左上：不赌默认值
            horizontalAlignment: TextEdit.AlignLeft
            // **不指定等宽**：日志正文是中文，而 Consolas 没有中文字形，一掺中文 Qt 就去
            // 回退表里捞，捞上来的往往正是宋体。这里用界面默认字体（见 qtquickcontrols2.conf）。
            font.pointSize: 9
            color: palette.windowText
            background: null // 边框与底色归外面那个 Rectangle，别画两层
            padding: 0
            text: root.log.lines.join("\n") // log 是 required：接错了让它当场报错，不兜成空白
        }
    }
}
