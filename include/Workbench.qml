// 应用装配根：静态声明官邸，任务仅借用设备族引用。
pragma ComponentBehavior: Bound
import QtQuick
import Lidar.UI
import Lidar.TaskUI
import Lidar.Mczt
import Lidar.Hfnl
import Lidar.Cdl5
import Lidar.Rayshining
import Lidar.Tcm232
import Lidar.FixedTask
import Lidar.CycleTask
import Lidar.SnakeTask

WorkbenchWindow {
    id: root
    title: qsTr("LiDAR 数据采集系统 %1").arg(Qt.application.version)
    readonly property list<GMBDeviceBase> gimbals: [mczt.family]
    readonly property list<DAQDeviceBase> cards: [hfnl.family, cdl5.family]
    devicePages: [mczt, hfnl, cdl5, laser, tcm]
    taskPages: [fixedTask, cycleTask, snakeTask]

    McztModule { id: mczt }
    HfnlModule { id: hfnl }
    Cdl5TenKModule { id: cdl5 }
    LaserUdpModule { id: laser }
    Tcm232UdpModule { id: tcm }
    FixedTaskModule { id: fixedTask; gimbals: root.gimbals; cards: root.cards }
    CycleTaskModule { id: cycleTask; gimbals: root.gimbals; cards: root.cards }
    SnakeTaskModule { id: snakeTask; gimbals: root.gimbals; cards: root.cards }
}
