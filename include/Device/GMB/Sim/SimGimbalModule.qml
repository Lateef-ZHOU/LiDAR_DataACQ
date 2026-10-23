pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 本型号拥有唯一强类型后端，所有含后端引用的创建参数只留在内部闭包。
GMBModule {
    id: root
    property real panSpeed: internals.controlParameters.panSpeedDefault
    property real tiltSpeed: internals.controlParameters.tiltSpeedDefault
    viewTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/GimbalCharts.qml",
        properties: Object.assign({ device: internals.device }, internals.device.chartParameters()) })
    connectionTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/SimGimbalConnection.qml",
        properties: ({ device: internals.device, settings: root }) })
    positioningTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/GimbalSection.qml",
        properties: Object.assign({ device: internals.device, settings: root }, internals.device.positioningParameters()) })
    modelControlTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/SimGimbalControl.qml",
        properties: ({ device: internals.device, settings: root, parameters: internals.controlParameters }) })
    objectName: "SimGimbalModule"
    readonly property string name: internals.device.displayName
    readonly property string subtitle: internals.device.subtitle
    readonly property bool isOpen: internals.device.isOpen
    readonly property bool isLocked: internals.device.isLocked
    readonly property string status: internals.device.status

    // 连接异步完成：启动期间的编辑仍归 QML，此时把最新值排入电机线程。
    // 对齐失败就关闭本次连接，不能让界面设置与仍在运行的电机限速分离。
    onIsOpenChanged: {
        if (root.isOpen && !internals.device.setSpeeds(root.panSpeed, root.tiltSpeed))
            internals.device.close()
    }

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
        readonly property SimGimbalDevice device: DeviceQmlFactory.simGimbal(root)
        readonly property var controlParameters: device.controlParameters()
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
