pragma ComponentBehavior: Bound
import QtQuick

ChartTabs {
    id: root
    required property var device
    required property var homPlotConfiguration
    required property var cdlPlotConfiguration
    tabs: [
        { title: qsTr("HOM 功率谱 3D"), view: homSurface },
        { title: qsTr("CDL 功率谱 3D"), view: cdlSurface },
        { title: qsTr("HOM 风速 | CNR"), view: homWind },
        { title: qsTr("CDL 风速 | CNR"), view: cdlWind },
        { title: qsTr("HOM 风羽图"), view: homBarb },
        { title: qsTr("CDL 风羽图"), view: cdlBarb }
    ]

    Component {
        id: homSurface
        SurfaceView {
            id: view
            specification: root.homPlotConfiguration
            Connections {
                target: root.device
                function onHomSpecReady(values) { view.updateSpectrum(values) }
            }
        }
    }
    Component {
        id: cdlSurface
        SurfaceView {
            id: view
            specification: root.cdlPlotConfiguration
            Connections {
                target: root.device
                function onCdlSpecReady(values) { view.updateSpectrum(values) }
            }
        }
    }
    Component {
        id: homWind
        Wind2DView {
            id: view
            specification: root.homPlotConfiguration
            Connections {
                target: root.device
                function onHomWSReady(values) { view.updateWS(values) }
                function onHomCNRReady(values) { view.updateCNR(values) }
            }
        }
    }
    Component {
        id: cdlWind
        Wind2DView {
            id: view
            specification: root.cdlPlotConfiguration
            Connections {
                target: root.device
                function onCdlWSReady(values) { view.updateWS(values) }
                function onCdlCNRReady(values) { view.updateCNR(values) }
            }
        }
    }
    Component {
        id: homBarb
        WindBarbItem {
            id: view
            readonly property var spec: root.homPlotConfiguration
            configuration: ({ heightBins: spec.rows, maxHeight: spec.rows * spec.gateSpacing,
                windowSeconds: spec.barbWindow, columnSeconds: spec.barbColumn })
            Connections {
                target: root.device
                function onHomProfileReady(time, height, speed, direction) { view.appendColumn(time, height, speed, direction) }
            }
        }
    }
    Component {
        id: cdlBarb
        WindBarbItem {
            id: view
            readonly property var spec: root.cdlPlotConfiguration
            configuration: ({ heightBins: spec.rows, maxHeight: spec.rows * spec.gateSpacing,
                windowSeconds: spec.barbWindow, columnSeconds: spec.barbColumn })
            Connections {
                target: root.device
                function onCdlProfileReady(time, height, speed, direction) { view.appendColumn(time, height, speed, direction) }
            }
        }
    }
}
