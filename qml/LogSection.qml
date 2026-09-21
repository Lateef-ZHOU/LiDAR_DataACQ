// LogSection —— 右栏最后一块分区：本台设备的日志（只读）。LogPanel + 外面那层
// CollapsibleSection 的 QML 对应物，**与其他分区同层**（2026-09-15 用户裁定，钉右下角那版已否）。
//
// 环只有 50 条，每来一条整份重取（DeviceLog::lines）比维护一个增量模型便宜。新消息自动滚到底。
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
        implicitHeight: 220
        color: palette.base
        border.color: palette.mid
        border.width: 1

        ListView {
            id: list
            anchors.fill: parent
            anchors.margins: 4
            clip: true
            model: root.log ? root.log.lines : []
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Text {
                required property string modelData
                width: list.width
                text: modelData
                // **不指定等宽**：日志正文是中文，而 Consolas 没有中文字形，一掺中文 Qt 就去
                // 回退表里捞，捞上来的往往正是宋体。这里用界面默认字体（见 qtquickcontrols2.conf）。
                font.pointSize: 9
                color: palette.windowText
                wrapMode: Text.Wrap
            }

            onCountChanged: positionViewAtEnd()
            Component.onCompleted: positionViewAtEnd()
        }
    }
}
