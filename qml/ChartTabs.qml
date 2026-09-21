// ChartTabs —— 几张图进标签页。官邸的绘图区 QML 用它把自家那几张摆好。
//
// **标题在这儿给**：从前是 chart 自己的 windowTitle（QWidget 的东西），如今图表不是控件了，
// 名字本就是展示的事，归摆放它的那份 QML。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    // [{ title: "…", view: <Component> }, …]
    required property var tabs
    spacing: 0

    TabBar {
        id: bar
        Layout.fillWidth: true
        Repeater {
            model: root.tabs
            delegate: TabButton {
                required property var modelData
                text: modelData.title
            }
        }
    }
    StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        currentIndex: bar.currentIndex
        Repeater {
            model: root.tabs
            delegate: Loader {
                required property var modelData
                sourceComponent: modelData.view
            }
        }
    }
}
