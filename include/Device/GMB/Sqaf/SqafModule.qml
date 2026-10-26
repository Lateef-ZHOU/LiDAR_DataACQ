pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// 末端页面独持具体型号后端，在这里连接业务、图窗与控制分区。
GMBModule {
    id: root
    // 官邸独持输入；分区只编辑这份状态，连接和发令时一次提交。
    property int serialPortIndex: internals.connectionParameters.serialPortDefault
    property int baudRateIndex: internals.connectionParameters.baudRateDefault
    property int dataBitsIndex: internals.connectionParameters.dataBitsDefault
    property int stopBitsIndex: internals.connectionParameters.stopBitsDefault
    property int parityIndex: internals.connectionParameters.parityDefault
    property int hSpeed: internals.controlParameters.speedDefault
    property int vSpeed: internals.controlParameters.speedDefault
    property int preset: internals.controlParameters.presetDefault
    mainPages: [Page {
        title: qsTr("角度")
        contentItem: GimbalCharts {
            device: internals.device
            configuration: internals.device.chartParameters().configuration
        }
    }]
    connectionSection: SqafConnection {
        device: internals.device
        settings: root
        parameters: internals.connectionParameters
    }
    positioningSection: GimbalSection {
        device: internals.device
        settings: root
        panMin: internals.positioningParameters.panMin
        panMax: internals.positioningParameters.panMax
        tiltMin: internals.positioningParameters.tiltMin
        tiltMax: internals.positioningParameters.tiltMax
    }
    modelControlSection: SqafControl {
        device: internals.device
        settings: root
        parameters: internals.controlParameters
    }
    objectName: "SqafModule"
    readonly property string name: internals.device.device.displayName
    readonly property string subtitle: internals.device.device.subtitle
    readonly property bool isOpen: internals.device.device.isOpen
    readonly property bool isLocked: internals.device.device.isLocked
    readonly property string holder: internals.device.device.holder

    function enlist(task): bool { return task.addGimbal(internals.device, root) }

    readonly property bool slipRing: internals.device.slipRing
    function mounting() { return internals.device.mounting }
    function withinTravel(pan, tilt): bool { return internals.device.withinTravel(pan, tilt) }
    function offerMount(card): void { card.addGimbal(internals.device) }
    signal mountingChanged(var mounting)
    Connections {
        target: internals.device
        function onMountingChanged(mounting): void { root.mountingChanged(mounting) }
    }

    QtObject {
        id: internals
        readonly property var positioningParameters: device.positioningParameters()
        readonly property SqafDevice device: DeviceQmlFactory.sqaf(root)
        readonly property var connectionParameters: device.connectionParameters()
        readonly property var controlParameters: device.controlParameters()
    }
    Connections {
        target: internals.device.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
