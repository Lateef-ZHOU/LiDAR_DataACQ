// 应用装配根：静态声明官邸，任务仅借用设备族引用。
pragma ComponentBehavior: Bound
import QtQuick
import Lidar.UI
import Lidar.TaskUI
import Lidar.Sqaf
import Lidar.Mczt
import Lidar.SimGimbal
import Lidar.Hfnl
import Lidar.LidarQ
import Lidar.SimCard
import Lidar.FixedTask
import Lidar.CycleTask
import Lidar.SnakeTask

WorkbenchWindow {
    id: root
    title: qsTr("LiDAR 数据采集系统 %1").arg(Qt.application.version)
    readonly property list<GMBDeviceBase> gimbals: [sqaf.family, mczt.family, simGimbal.family]
    readonly property list<DAQDeviceBase> cards: [hfnl.family, lidar450.family, lidar640.family, simCard.family]
    devicePages: [sqaf, mczt, simGimbal, hfnl, lidar450, lidar640, simCard]
    taskPages: [fixedTask, cycleTask, snakeTask]

    SqafModule { id: sqaf }
    McztModule { id: mczt }
    SimGimbalModule { id: simGimbal }
    HfnlModule { id: hfnl }
    LidarQ450Module { id: lidar450 }
    LidarQ640Module { id: lidar640 }
    SimCardModule { id: simCard; gimbals: root.gimbals }
    FixedTaskModule { id: fixedTask; gimbals: root.gimbals; cards: root.cards }
    CycleTaskModule { id: cycleTask; gimbals: root.gimbals; cards: root.cards }
    SnakeTaskModule { id: snakeTask; gimbals: root.gimbals; cards: root.cards }
}
