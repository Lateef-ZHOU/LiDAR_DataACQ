pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 任务的 QML 入口拥有编排对象；协程内部仍直接使用设备族与 Collector。
ModulePage {
    id: root
    logSource: root
    objectName: "SnakeTaskModule"
    required property var deviceHub
    readonly property string kind: "task"
    readonly property string name: internals.description.name
    readonly property string subtitle: internals.description.subtitle
    readonly property bool running: internals.task.running
    mainMinWidth: 560
    mainMargin: 12
    viewTemplate: Templates.bind(internals.description.view)
    readonly property var cardLimits: deviceHub.devices
        .map(device => device as DAQModule).filter(card => card !== null)
        .map(card => card.acquisitionParameters)
    sectionTemplates: internals.description.sections.map(section => Templates.bind(Object.assign({}, section, {
        properties: Object.assign({}, section.properties, section.planRole === "consumer" ? {
            accumMin: Math.max(1, ...root.cardLimits.map(limits => limits.accumMin)),
            accumMax: Math.min(2147483647, ...root.cardLimits.map(limits => limits.accumMax))
        } : {})
    })))
    signal logMessage(string text)
    function start(azimuths, elevation): bool {
        const gimbal = internals.task.gimbal
        return internals.task.start(azimuths, elevation, gimbal ? gimbal.moveParameters() : {})
    }
    function stop(): void { internals.task.stop() }
    Component.onCompleted: {
        for (const device of deviceHub.devices) device.enlist(internals.task)
    }
    QtObject {
        id: internals
        readonly property var task: TaskQmlFactory.snake(root)
        readonly property var description: TaskQmlFactory.describe(task)
    }
    Connections {
        target: internals.task
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
