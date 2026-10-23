pragma ComponentBehavior: Bound
import QtQuick
import "qrc:/qt/qml/Lidar/QmlTemplate.js" as Templates

// 任务的 QML 入口拥有编排对象；协程内部仍直接使用设备族与 Collector。
ModulePage {
    id: root
    logSource: root
    objectName: "CycleTaskModule"
    required property var deviceHub
    readonly property string kind: "task"
    readonly property string name: internals.task.displayName
    readonly property string subtitle: internals.task.subtitle
    readonly property bool running: internals.task.running
    mainMinWidth: 560
    mainMargin: 12
    // 每个任务官邸独持草稿；分区只编辑这份状态，start 才提交运行快照。
    // 类型化对象引用在设备 QML 退场时自动失效；retiring 后移除空项。
    property list<GMBModule> gimbals: []
    property list<DAQModule> cards: []
    property GMBModule gimbal: null
    property list<DAQModule> pickedCards: []
    readonly property var settingsParameters: internals.task.settingsParameters
    property int accum: settingsParameters.accumDefault
    property int settle: settingsParameters.settleDefault
    property bool save: false
    property url saveDir: settingsParameters.saveDirDefault
    readonly property int accumMin: Math.max(1, ...cards.filter(card => card !== null).map(card => card.acquisitionParameters.accumMin))
    readonly property int accumMax: Math.min(2147483647, ...cards.filter(card => card !== null).map(card => card.acquisitionParameters.accumMax))
    // 官邸决定页面和分区；ModulePage 只创建一个 provider，供预览和 consumer 共用。
    viewTemplate: Templates.bind({ source: "qrc:/qt/qml/Lidar/TaskPlanView.qml",
        properties: ({ task: internals.task, settings: root, pathStyle: BeamCompass.Cycle }) })
    sectionTemplates: [
        Templates.bind({ source: "qrc:/qt/qml/Lidar/TaskSelectionSection.qml", properties: ({ settings: root }) }),
        Templates.bind({ source: "qrc:/qt/qml/Lidar/CycleTaskPlan.qml", planRole: "provider",
            properties: ({ task: internals.task }) }),
        Templates.bind({ source: "qrc:/qt/qml/Lidar/TaskSaveSection.qml", properties: ({ settings: root }) }),
        Templates.bind({ source: "qrc:/qt/qml/Lidar/TaskRunSection.qml", planRole: "consumer",
            properties: ({ settings: root }) })
    ]
    signal logMessage(string text)
    function start(azimuths, elevation): bool {
        return internals.task.start(gimbal, pickedCards, azimuths, elevation, accum, settle, save, saveDir,
                                    gimbal ? gimbal.moveParameters() : {})
    }
    function stop(): void { internals.task.stop() }
    Component.onCompleted: {
        const mounts = [], receivers = []
        for (const device of deviceHub.devices) {
            if (!device.enlist(internals.task)) continue
            if (device as GMBModule) mounts.push(device)
            else if (device as DAQModule) receivers.push(device)
        }
        gimbals = mounts
        cards = receivers
        gimbal = mounts.length ? mounts[0] : null
    }
    QtObject {
        id: internals
        readonly property CycleTask task: TaskQmlFactory.cycle(root)
    }
    Connections {
        target: internals.task
        function onLogMessage(text): void { root.logMessage(text) }
        function onDeviceRemoved(device): void {
            root.gimbals = root.gimbals.filter(item => item !== null && item !== device)
            root.cards = root.cards.filter(item => item !== null && item !== device)
            root.pickedCards = root.pickedCards.filter(item => item !== null && item !== device)
            if (!root.gimbal || root.gimbal === device)
                root.gimbal = root.gimbals.length ? root.gimbals[0] : null
        }
    }
}
