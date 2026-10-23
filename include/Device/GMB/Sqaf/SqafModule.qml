pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 本型号拥有唯一强类型后端，所有含后端引用的创建参数只留在内部闭包。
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
    viewTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/GimbalCharts.qml",
        properties: Object.assign({ device: internals.device }, internals.device.chartParameters()) })
    connectionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/SqafConnection.qml",
        properties: ({ device: internals.device, settings: root, parameters: internals.connectionParameters }) })
    positioningTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/GimbalSection.qml",
        properties: Object.assign({ device: internals.device, settings: root }, internals.device.positioningParameters()) })
    modelControlTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/SqafControl.qml",
        properties: ({ device: internals.device, settings: root, parameters: internals.controlParameters }) })
    objectName: "SqafModule"
    readonly property string name: internals.device.displayName
    readonly property string subtitle: internals.device.subtitle
    readonly property bool isOpen: internals.device.isOpen
    readonly property bool isLocked: internals.device.isLocked
    readonly property string status: internals.device.status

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
        readonly property SqafDevice device: DeviceQmlFactory.sqaf(root)
        readonly property var connectionParameters: device.connectionParameters()
        readonly property var controlParameters: device.controlParameters()
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
