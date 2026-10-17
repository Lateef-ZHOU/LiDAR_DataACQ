// 虚拟采集卡的五张图。Beta 紧邻 VTK 功率谱，两者由同一份 worker 谱驱动。
pragma ComponentBehavior: Bound // Component 里按 id 取 root：绑定到本文件的作用域，qmllint 不再报未限定访问
import QtQuick

ChartTabs {
    id: root
    required property var device
    tabs: [
        { title: qsTr("功率谱 3D"), view: spec },
        { title: qsTr("Surface · Beta"), view: beta },
        { title: qsTr("风速 | CNR"), view: wind },
        { title: qsTr("风羽图"), view: barb },
        { title: qsTr("风场真值"), view: truth }
    ]

    Component { id: spec; Spec3DView { chart: root.device.spec3D } }
    Component { id: beta; BetaSurfaceView { chart: root.device.surfaceBeta } }
    Component { id: wind; Wind2DView { chart: root.device.wind2D } }
    Component { id: barb; WindBarbView { chart: root.device.barb } }
    Component { id: truth; WindBarbView { chart: root.device.truth } }
}
