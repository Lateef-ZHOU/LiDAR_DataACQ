pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 本型号拥有唯一强类型后端，所有含后端引用的创建参数只留在内部闭包。
DAQModule {
    id: root
    // 待连接表单；编辑不修改 Handle 的运行快照。
    property int networkInterfaceIndex: internals.connectionParameters.networkInterfaceDefault
    property string hostIPv4: internals.connectionParameters.hostIPv4Default
    property int hostPort: internals.connectionParameters.hostPortDefault
    property string deviceIPv4: internals.connectionParameters.deviceIPv4Default
    property int devicePort: internals.connectionParameters.devicePortDefault
    property string deviceMAC: internals.connectionParameters.deviceMACDefault
    viewTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/LidarQCharts.qml",
        properties: Object.assign({ device: internals.device }, internals.device.chartParameters()) })
    connectionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/PcapCard.qml",
        properties: ({ device: internals.device, settings: root, parameters: internals.connectionParameters }) })
    acquisitionParameters: internals.device.acquisitionParameters
    acquisitionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/DAQControl.qml",
        properties: ({ device: internals.device, acquisition: root, sendParameters: true }) })
    objectName: "LidarQ450Module"
    readonly property string name: internals.device.displayName
    readonly property string subtitle: internals.device.subtitle
    readonly property bool isOpen: internals.device.isOpen
    readonly property bool isLocked: internals.device.isLocked
    readonly property string status: internals.device.status

    function enlist(task): bool { return task.addCard(internals.device, root) }

    QtObject {
        id: internals
        readonly property var connectionParameters: device.connectionParameters
        readonly property LidarQ450x200Device device: DeviceQmlFactory.lidarQ450(root)
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
