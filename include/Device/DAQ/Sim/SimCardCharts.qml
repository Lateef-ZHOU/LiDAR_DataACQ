// SimCardCharts —— 虚拟采集卡的绘图区：与真卡同样三张（功率谱 3D / 风速 | CNR / 风羽图）之外多一张「风场真值」，
// 四张进标签页。真值那张是官邸按节拍把此刻的虚拟风场按门距竖直取样画成的风羽，排在反演风羽图旁边，一眼能比。
pragma ComponentBehavior: Bound // Component 里按 id 取 root：绑定到本文件的作用域，qmllint 不再报未限定访问
import QtQuick

ChartTabs {
    id: root
    required property var device
    tabs: [
        { title: qsTr("功率谱 3D"), view: spec },
        { title: qsTr("风速 | CNR"), view: wind },
        { title: qsTr("风羽图"), view: barb },
        { title: qsTr("风场真值"), view: truth }
    ]

    Component { id: spec; Spec3DView { chart: root.device.spec3D } }
    Component { id: wind; Wind2DView { chart: root.device.wind2D } }
    Component { id: barb; WindBarbView { chart: root.device.barb } }
    Component { id: truth; WindBarbView { chart: root.device.truth } }
}
