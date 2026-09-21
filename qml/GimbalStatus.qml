// GimbalStatus —— 云台族的「状态展示」分区：四个实时角度读数。AngleReadoutCard 的 QML 对应物。
//
// **住族层**（同 GMBDevice::makeSections 里那一块）：两台云台交出的回显形状一样，
// 放这里两台都自动有。数据走的还是角度图那条主线程通路——接 GMBAngleChart::appended，
// 不另开一条：真源只有一份。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("状态展示")

    function fmt(v) {
        return (v === undefined || isNaN(v)) ? "—" : v.toFixed(2) + "°"
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 16
        rowSpacing: 2

        // 读数用等宽（数位对齐）。**只在纯数字处用**：Consolas 没有中文字形，一掺中文 Qt 就去
        // 回退表里捞，捞上来的往往正是宋体——日志那块因此不指定等宽（见 LogSection.qml）。
        Label { text: qsTr("云台水平"); color: palette.placeholderText }
        Label { text: qsTr("云台俯仰"); color: palette.placeholderText }
        Label { id: pan;  text: "—"; font.family: "Consolas"; font.pointSize: 13 }
        Label { id: tilt; text: "—"; font.family: "Consolas"; font.pointSize: 13 }

        Label { text: qsTr("世界方位"); color: palette.placeholderText; Layout.topMargin: 6 }
        Label { text: qsTr("世界高度"); color: palette.placeholderText; Layout.topMargin: 6 }
        Label { id: azimuth;   text: "—"; font.family: "Consolas"; font.pointSize: 13 }
        Label { id: elevation; text: "—"; font.family: "Consolas"; font.pointSize: 13 }
    }

    Connections {
        target: root.device ? root.device.angleChart : null
        function onAppended(t, p, ti, az, el) {
            pan.text = root.fmt(p)
            tilt.text = root.fmt(ti)
            azimuth.text = root.fmt(az)
            elevation.text = root.fmt(el)
        }
    }
}
