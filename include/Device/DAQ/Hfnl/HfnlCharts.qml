// HfnlCharts —— 国实采集卡的绘图区：双通道（HOM / CDL）各三张，共六张进标签页。
// 官邸只做这一件事：把图表与它们的名字摆进标签页；每张图自己怎么摆（画布 + 控件条）归各自的 View。
pragma ComponentBehavior: Bound // Component 里按 id 取 root：绑定到本文件的作用域，qmllint 不再报未限定访问
import QtQuick

ChartTabs {
    id: root
    required property var device
    tabs: [
        { title: qsTr("HOM 功率谱 3D"), view: homSurface },
        { title: qsTr("HOM VTK 对照"), view: homSpec },
        { title: qsTr("CDL 功率谱 3D"), view: cdlSurface },
        { title: qsTr("CDL VTK 对照"), view: cdlSpec },
        { title: qsTr("HOM 风速 | CNR"), view: homWind },
        { title: qsTr("CDL 风速 | CNR"), view: cdlWind },
        { title: qsTr("HOM 风羽图"), view: homBarb },
        { title: qsTr("CDL 风羽图"), view: cdlBarb }
    ]

    Component { id: homSurface; SurfaceView { chart: root.device.homSurface } }
    Component { id: homSpec; Spec3DView { chart: root.device.hom3D } }
    Component { id: cdlSurface; SurfaceView { chart: root.device.cdlSurface } }
    Component { id: cdlSpec; Spec3DView { chart: root.device.cdl3D } }
    Component { id: homWind; Wind2DView { chart: root.device.hom2D } }
    Component { id: cdlWind; Wind2DView { chart: root.device.cdl2D } }
    Component { id: homBarb; WindBarbView { chart: root.device.homBarb } }
    Component { id: cdlBarb; WindBarbView { chart: root.device.cdlBarb } }
}
