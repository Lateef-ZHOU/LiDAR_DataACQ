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
    // 配置加载完成后再连接，后端仍只由所属官邸调用。
    function open(): bool { return internals.device.open(panSpeed, tiltSpeed) }
    function applyConfiguration(value): bool {
        panSpeed = value.panSpeedDegS
        tiltSpeed = value.tiltSpeedDegS
        return internals.device.setMounting(value.mounting.azimuthDeg,
            value.mounting.elevationDeg, value.mounting.rollDeg)
    }
    function configuration() {
        const pose = mounting()
        return { mounting: { azimuthDeg: pose.azimuth, elevationDeg: pose.elevation, rollDeg: pose.roll },
            panSpeedDegS: panSpeed, tiltSpeedDegS: tiltSpeed }
    }
    signal configurationChanged()
    onPanSpeedChanged: configurationChanged()
    onTiltSpeedChanged: configurationChanged()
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
        function onMountingChanged(mounting): void { root.mountingChanged(mounting); root.configurationChanged() }
    }

    QtObject {
        id: internals
        readonly property var positioningParameters: device.positioningParameters()
        readonly property SimGimbalDevice device: DeviceQmlFactory.simGimbal(root)
        readonly property var controlParameters: device.controlParameters()
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
