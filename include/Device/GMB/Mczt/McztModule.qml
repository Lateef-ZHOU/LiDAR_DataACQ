pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 本型号拥有唯一强类型后端，所有含后端引用的创建参数只留在内部闭包。
GMBModule {
    id: root
    // 待连接表单；编辑不修改 Handle 的运行快照。
    property int networkInterfaceIndex: internals.connectionParameters.networkInterfaceDefault
    property string hostIPv4: internals.connectionParameters.hostIPv4Default
    property int hostPort: internals.connectionParameters.hostPortDefault
    property string deviceIPv4: internals.connectionParameters.deviceIPv4Default
    property int devicePort: internals.connectionParameters.devicePortDefault
    property string deviceMAC: internals.connectionParameters.deviceMACDefault
    property real panSpeed: internals.controlParameters.panSpeedDefault
    property real tiltSpeed: internals.controlParameters.tiltSpeedDefault
    function moveParameters() { return ({ panSpeed: root.panSpeed, tiltSpeed: root.tiltSpeed }) }
    viewTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/GimbalCharts.qml",
        properties: Object.assign({ device: internals.device }, internals.device.chartParameters()) })
    connectionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/PcapCard.qml",
        properties: ({ device: internals.device, settings: root, parameters: internals.connectionParameters }) })
    positioningTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/GimbalSection.qml",
        properties: Object.assign({ device: internals.device, settings: root }, internals.device.positioningParameters()) })
    modelControlTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/McztControl.qml",
        properties: Object.assign({ device: internals.device, settings: root, parameters: internals.controlParameters },
                                   internals.device.positioningParameters()) })
    objectName: "McztModule"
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
        readonly property var connectionParameters: device.connectionParameters
        readonly property McztDevice device: DeviceQmlFactory.mczt(root)
        readonly property var controlParameters: device.controlParameters()
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
