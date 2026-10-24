import QtQuick

// 精简版只装配两台虚拟设备；各自页面持有后端并自动连接。
Item {
    id: hub
    objectName: "QMLDeviceHub"
    readonly property list<GMBModule> gimbals: [simGimbal]
    readonly property list<DAQModule> cards: [simCard]
    readonly property list<DeviceModule> devices: [simGimbal, simCard]
    SimGimbalModule { id: simGimbal }
    SimCardModule { id: simCard; gimbals: hub.gimbals }
}
