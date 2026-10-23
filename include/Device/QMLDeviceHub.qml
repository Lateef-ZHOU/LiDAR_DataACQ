import QtQuick

// 固定设备清单只在 QML 装配根声明；每个模块自行拥有业务对象及对外入口。
Item {
    id: hub
    objectName: "QMLDeviceHub"
    readonly property list<GMBModule> gimbals: [sqaf, mczt, simGimbal]
    readonly property list<DAQModule> cards: [hfnl, lidar450, lidar640, simCard]
    readonly property list<DeviceModule> devices: [sqaf, mczt, simGimbal, hfnl, lidar450, lidar640, simCard]
    SqafModule { id: sqaf }
    McztModule { id: mczt }
    SimGimbalModule { id: simGimbal }
    HfnlModule { id: hfnl }
    LidarQ450Module { id: lidar450 }
    LidarQ640Module { id: lidar640 }
    SimCardModule { id: simCard; gimbals: hub.gimbals }
}
