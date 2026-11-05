// 应用装配根：全部桌面官邸常驻，分窗比较布局；任务只借用设备族引用。
pragma ComponentBehavior: Bound
import QtQuick
import Lidar.UI
import Lidar.TaskUI
import Lidar.Mczt
import Lidar.Sqaf
import Lidar.SimGimbal
import Lidar.Hfnl
import Lidar.LidarQ
import Lidar.SimCard
import Lidar.Cdl5
import Lidar.Rayshining
import Lidar.Tcm232
import Lidar.FixedTask
import Lidar.CycleTask
import Lidar.SnakeTask

WorkbenchWindow {
    id: root
    objectName: "motionWindow"
    title: qsTr("LiDAR %1 · 转台与任务").arg(Qt.application.version)
    readonly property list<GMBDeviceBase> gimbals: [mczt.family, sqaf.family, simGimbal.family]
    readonly property list<DAQDeviceBase> cards: [hfnl.family, lidar450.family, lidar640.family,
        cdl4.family, cdl5.family, cdl10.family, simCard.family]
    devicePages: [mczt, sqaf, simGimbal]
    taskPages: [fixedTask, cycleTask, snakeTask]

    WorkbenchWindow {
        objectName: "acquisitionWindow"
        title: qsTr("LiDAR %1 · 采集卡").arg(Qt.application.version)
        devicePages: [hfnl, lidar450, lidar640, cdl4, cdl5, cdl10, simCard]
        taskPages: []
    }
    WorkbenchWindow {
        objectName: "serialWindow"
        title: qsTr("LiDAR %1 · 串口设备").arg(Qt.application.version)
        devicePages: [laserSerial, tcmSerial]
        taskPages: []
    }
    WorkbenchWindow {
        objectName: "networkWindow"
        title: qsTr("LiDAR %1 · 网口设备").arg(Qt.application.version)
        devicePages: [laser, tcm]
        taskPages: []
    }

    McztModule { id: mczt }
    SqafModule { id: sqaf }
    SimGimbalModule { id: simGimbal }
    HfnlModule { id: hfnl }
    LidarQ450Module { id: lidar450 }
    LidarQ640Module { id: lidar640 }
    Cdl5FourKModule { id: cdl4 }
    Cdl5FiveKModule { id: cdl5 }
    Cdl5TenKModule { id: cdl10 }
    SimCardModule { id: simCard; gimbals: root.gimbals }
    LaserModule { id: laserSerial }
    Tcm232Module { id: tcmSerial }
    LaserUdpModule { id: laser }
    Tcm232UdpModule { id: tcm }
    FixedTaskModule { id: fixedTask; gimbals: root.gimbals; cards: root.cards }
    CycleTaskModule { id: cycleTask; gimbals: root.gimbals; cards: root.cards }
    SnakeTaskModule { id: snakeTask; gimbals: root.gimbals; cards: root.cards }
}
