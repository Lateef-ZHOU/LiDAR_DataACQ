pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// 末端页面独持具体型号后端，在这里连接业务、图窗与控制分区。
GMBModule {
    id: root
    property real panSpeed: internals.controlParameters.panSpeedDefault
    property real tiltSpeed: internals.controlParameters.tiltSpeedDefault
    mainPages: [Page {
        title: qsTr("角度")
        contentItem: GimbalCharts {
            device: internals.device
            configuration: internals.device.chartParameters().configuration
        }
    }]
    connectionSection: SimGimbalConnection {
        device: internals.device
        settings: root
    }
    positioningSection: GimbalSection {
        device: internals.device
        settings: root
        panMin: internals.positioningParameters.panMin
        panMax: internals.positioningParameters.panMax
        tiltMin: internals.positioningParameters.tiltMin
        tiltMax: internals.positioningParameters.tiltMax
    }
    modelControlSection: SimGimbalControl {
        device: internals.device
        settings: root
        parameters: internals.controlParameters
    }
    objectName: "SimGimbalModule"
    readonly property string name: internals.device.device.displayName
    readonly property string subtitle: internals.device.device.subtitle
    readonly property bool isOpen: internals.device.device.isOpen
    readonly property bool isLocked: internals.device.device.isLocked
    readonly property string holder: internals.device.device.holder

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
        readonly property var positioningParameters: device.positioningParameters()
        readonly property SimGimbalDevice device: DeviceQmlFactory.simGimbal(root)
        readonly property var controlParameters: device.controlParameters()
    }
    Connections {
        target: internals.device.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
