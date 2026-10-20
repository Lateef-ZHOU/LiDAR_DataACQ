pragma ComponentBehavior: Bound
import QtQuick

ChartTabs {
    id: root
    required property var device
    required property var truthConfiguration
    required property var plotConfiguration
    tabs: [
        { title: qsTr("功率谱 3D"), view: surface },
        { title: qsTr("风速 | CNR"), view: wind },
        { title: qsTr("风羽图"), view: barb },
        { title: qsTr("风场真值"), view: truth }
    ]

    Component {
        id: surface
        SurfaceView {
            id: view
            specification: root.plotConfiguration
            Connections {
                target: root.device
                function onSpecReady(values) { view.updateSpectrum(values) }
            }
        }
    }
    Component {
        id: wind
        Wind2DView {
            id: view
            specification: root.plotConfiguration
            Connections {
                target: root.device
                function onWsReady(values) { view.updateWS(values) }
                function onCnrReady(values) { view.updateCNR(values) }
            }
        }
    }
    Component {
        id: barb
        WindBarbItem {
            id: view
            readonly property var spec: root.plotConfiguration
            configuration: ({ heightBins: spec.rows, maxHeight: spec.rows * spec.gateSpacing,
                windowSeconds: spec.barbWindow, columnSeconds: spec.barbColumn })
            Connections {
                target: root.device
                function onProfileReady(time, height, speed, direction) { view.appendColumn(time, height, speed, direction) }
            }
        }
    }
    Component {
        id: truth
        WindBarbItem {
            id: view
            objectName: "truthChart"
            configuration: root.truthConfiguration
            Connections {
                target: root.device
                function onTruthReady(time, height, speed, direction) { view.appendColumn(time, height, speed, direction) }
            }
            Component.onCompleted: root.device.publishTruth()
        }
    }
}
