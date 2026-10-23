pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 本型号拥有唯一强类型后端，所有含后端引用的创建参数只留在内部闭包。
DAQModule {
    id: root
    viewTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/LidarQCharts.qml",
        properties: Object.assign({ device: internals.device }, internals.device.chartParameters()) })
    connectionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/PcapCard.qml", properties: ({ net: internals.device.network }) })
    acquisitionParameters: internals.device.acquisitionParameters
    acquisitionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/DAQControl.qml",
        properties: Object.assign({ device: internals.device, sendParameters: true }, root.acquisitionParameters) })
    objectName: "LidarQ640Module"
    readonly property string name: internals.device.displayName
    readonly property string subtitle: internals.device.subtitle
    readonly property bool isOpen: internals.device.isOpen
    readonly property bool isLocked: internals.device.isLocked
    readonly property string status: internals.device.status

    function enlist(task): void { task.addCard(internals.device) }

    QtObject {
        id: internals
        readonly property LidarQ640x128Device device: DeviceQmlFactory.lidarQ640(root)
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
