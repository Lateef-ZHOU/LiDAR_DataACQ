// 应用装配根：四台实物设备与三个任务常驻，任务只借用设备族引用。
pragma ComponentBehavior: Bound
import QtQuick
import Lidar.UI
import Lidar.TaskUI
import Lidar.Mczt
import Lidar.Cdl5
import Lidar.Rayshining
import Lidar.Tcm232
import Lidar.FixedTask
import Lidar.CycleTask
import Lidar.SnakeTask

WorkbenchWindow {
    id: root
    objectName: "workbenchWindow"
    title: qsTr("LiDAR 数据采集系统 %1").arg(Qt.application.version)
    readonly property list<QtObject> gimbals: [mczt.family] // 云台族基不是 QObject，名单持有设备对象本身
    readonly property list<DAQDeviceBase> cards: [cdl10.family]
    devicePages: [mczt, cdl10, tcm, laser]
    taskPages: [fixedTask, cycleTask, snakeTask]

    McztModule { id: mczt }
    Cdl5TenKModule { id: cdl10 }
    Tcm232UdpModule { id: tcm }
    LaserUdpModule { id: laser }
    FixedTaskModule { id: fixedTask; gimbals: root.gimbals; cards: root.cards }
    CycleTaskModule { id: cycleTask; gimbals: root.gimbals; cards: root.cards }
    SnakeTaskModule { id: snakeTask; gimbals: root.gimbals; cards: root.cards }
}
