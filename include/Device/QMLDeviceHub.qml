import QtQuick

// 精简版只装配两台虚拟设备；各自页面持有后端；配置就位后统一请求连接。
Item {
    id: hub
    objectName: "QMLDeviceHub"
    readonly property list<GMBModule> gimbals: [simGimbal]
    readonly property list<DAQModule> cards: [simCard]
    readonly property list<DeviceModule> devices: [simGimbal, simCard]
    readonly property bool ready: simGimbal.isOpen && simCard.isOpen
    signal configurationChanged()
    function applyConfiguration(value): bool {
        if (!simGimbal.applyConfiguration(value.gimbal)) return false
        simCard.applyConfiguration(value.field, value.detector, value.environment)
        return true
    }
    function configuration() {
        const scene = simCard.configuration()
        return { version: 1, gimbal: simGimbal.configuration(), field: scene.field,
            detector: scene.detector, environment: scene.environment }
    }
    function open(): bool { return simGimbal.open() && simCard.open() }
    SimGimbalModule { id: simGimbal; onConfigurationChanged: hub.configurationChanged() }
    SimCardModule { id: simCard; gimbals: hub.gimbals; onConfigurationChanged: hub.configurationChanged() }
}
