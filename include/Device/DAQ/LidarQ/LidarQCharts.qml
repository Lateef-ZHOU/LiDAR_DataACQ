// LidarQCharts —— 国耀采集卡的绘图区：功率谱 3D / 风速 | CNR / 风羽图，三张进标签页。
pragma ComponentBehavior: Bound // Component 里按 id 取 root：绑定到本文件的作用域，qmllint 不再报未限定访问
import QtQuick

ChartTabs {
    id: root
    required property var device
    tabs: [
        { title: qsTr("功率谱 3D"), view: surface },
        { title: qsTr("VTK 对照"), view: spec },
        { title: qsTr("风速 | CNR"), view: wind },
        { title: qsTr("风羽图"), view: barb }
    ]

    Component { id: surface; SurfaceView { chart: root.device.surface } }
    Component { id: spec; Spec3DView { chart: root.device.spec3D } }
    Component { id: wind; Wind2DView { chart: root.device.wind2D } }
    Component { id: barb; WindBarbView { chart: root.device.barb } }
}
