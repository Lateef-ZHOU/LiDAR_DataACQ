pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 本型号拥有唯一强类型后端，所有含后端引用的创建参数只留在内部闭包。
DAQModule {
    id: root
    viewTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/SimCardCharts.qml",
        properties: Object.assign({ device: internals.device }, internals.device.chartParameters()) })
    connectionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/SimCardField.qml", properties: ({ device: internals.device }) })
    acquisitionParameters: internals.device.acquisitionParameters
    acquisitionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/SimCardControl.qml",
        properties: Object.assign({ device: internals.device }, root.acquisitionParameters) })
    objectName: "SimCardModule"
    readonly property string name: internals.device.displayName
    readonly property string subtitle: internals.device.subtitle
    readonly property bool isOpen: internals.device.isOpen
    readonly property bool isLocked: internals.device.isLocked
    readonly property string status: internals.device.status

    function enlist(task): void { task.addCard(internals.device) }

    required property list<GMBModule> gimbals
    function worldHistory(gimbal, begin, end) {
        return gimbal && root.gimbals.includes(gimbal) ? gimbal.worldHistory(begin, end) : undefined
    }

    Component.onCompleted: {
        for (const gimbal of gimbals) gimbal.offerMount(internals.device)
    }

    QtObject {
        id: internals
        readonly property SimCardDevice device: DeviceQmlFactory.simCard(root)
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
