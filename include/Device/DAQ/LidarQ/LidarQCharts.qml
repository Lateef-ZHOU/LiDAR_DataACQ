// LidarQCharts —— 国耀采集卡的绘图区：功率谱 3D / 风速 | CNR / 风羽图，三张进标签页。
import QtQuick
import QtQuick.Layouts
import Lidar

ChartTabs {
    id: root
    required property var device
    tabs: [
        { title: qsTr("功率谱 3D"), view: spec },
        { title: qsTr("风速 | CNR"), view: wind },
        { title: qsTr("风羽图"), view: barb }
    ]

    Component { id: spec; Spec3DView { chart: root.device.spec3D } }
    Component { id: wind; Wind2DView { chart: root.device.wind2D } }
    Component { id: barb; WindBarbView { chart: root.device.barb } }
}
