pragma ComponentBehavior: Bound
import QtQuick

// 进程启动编排：只调用 QML 官邸，不借出后端；运行仍由三个独立任务负责。
QtObject {
    id: session
    required property QMLDeviceHub hub
    required property FixedTaskModule fixedTask
    required property CycleTaskModule cycleTask
    required property SnakeTaskModule snakeTask
    property SimulationConfig configurationFile: null
    property var initialConfiguration: null
    property var startupRequest: null
    readonly property bool commandLine: startupRequest !== null
    property bool initialized: false
    property var pendingTask: null
    property var activeTask: null
    signal exitRequested(int code)
    signal logMessage(string message)

    function initialize(): void {
        if (initialConfiguration && !hub.applyConfiguration(initialConfiguration)) {
            exitRequested(1)
            return
        }
        initialConfiguration = null // 不维护设置副本；保存时从拥有者收集。
        if (startupRequest) {
            pendingTask = startupRequest.kind === "fixedAxis" ? fixedTask
                : startupRequest.kind === "cycleAxis" ? cycleTask : snakeTask
            pendingTask.accum = startupRequest.accumulate
            pendingTask.settle = startupRequest.settle
            pendingTask.planPage.elevation = startupRequest.elevation
            pendingTask.planPage.azimuths = startupRequest.azimuths
        }
        initialized = true
        if (!hub.open()) {
            exitRequested(1)
            return
        }
        Qt.callLater(startPending)
    }
    function startPending(): void {
        if (!pendingTask || !hub.ready) return
        const task = pendingTask
        pendingTask = null
        activeTask = task
        if (!task.start(task.planPage.azimuths, task.planPage.elevation)) {
            activeTask = null
            exitRequested(1)
        } else {
            logMessage(qsTr("设备已就绪，%1已启动；Ctrl+C / SIGTERM 停止").arg(task.name))
        }
    }
    function checkCompletion(): void {
        // 运行通知可能从协程恢复栈发出，延后检查，避免在该栈内销毁协程。
        if (activeTask && !activeTask.running) {
            activeTask = null
            logMessage(qsTr("采集任务已结束"))
            exitRequested(1)
        }
    }
    function cancel(): void {
        pendingTask = null
        activeTask = null
        for (const task of [fixedTask, cycleTask, snakeTask])
            if (task.running) task.stop()
        logMessage(qsTr("任务已取消，退出事件循环"))
        exitRequested(0)
    }
    function saveConfiguration(): void {
        if (initialized && configurationFile && !commandLine)
            configurationFile.save(hub.configuration())
    }
    property Connections hubConnection: Connections {
        target: session.hub
        function onReadyChanged(): void { Qt.callLater(session.startPending) }
        function onConfigurationChanged(): void {
            if (session.initialized) Qt.callLater(session.saveConfiguration)
        }
    }
    property Connections taskConnection: Connections {
        target: session.activeTask
        function onRunningChanged(): void { Qt.callLater(session.checkCompletion) }
    }
    property Connections fixedLog: Connections {
        target: session.fixedTask
        function onLogMessage(text): void { session.logMessage(text) }
    }
    property Connections cycleLog: Connections {
        target: session.cycleTask
        function onLogMessage(text): void { session.logMessage(text) }
    }
    property Connections snakeLog: Connections {
        target: session.snakeTask
        function onLogMessage(text): void { session.logMessage(text) }
    }
    property Connections gimbalLog: Connections {
        target: session.hub.gimbals[0]
        function onLogMessage(text): void { session.logMessage(text) }
    }
    property Connections cardLog: Connections {
        target: session.hub.cards[0]
        function onLogMessage(text): void { session.logMessage(text) }
    }
    property Connections configLog: Connections {
        target: session.configurationFile
        function onSaveFailed(text): void { session.hub.cards[0].logMessage(text) }
    }
}
