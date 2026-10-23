pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 本型号的公开入口。C++ 业务对象只存在于内部 id 作用域，顶层只装配创建描述。
Item {
    id: root
    objectName: "SimGimbalModule"
    readonly property string kind: "device"
    readonly property string name: internals.description.name
    readonly property string subtitle: internals.description.subtitle
    readonly property bool isOpen: internals.device.isOpen
    readonly property bool isLocked: internals.device.isLocked
    readonly property string status: internals.device.status
    readonly property int mainMinWidth: 480
    readonly property int mainMargin: 0
    readonly property var viewTemplate: Templates.bind(internals.description.view)
    readonly property var sectionTemplates: internals.description.sections.map(Templates.bind)
    signal logMessage(string text)

    function enlist(task): void { task.addGimbal(internals.device, root) }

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
        readonly property var device: DeviceQmlFactory.simGimbal(root)
        readonly property var description: DeviceQmlFactory.describe(device)
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
