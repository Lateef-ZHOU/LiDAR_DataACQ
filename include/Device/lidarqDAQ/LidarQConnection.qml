// LidarQConnection —— 国耀采集卡的「设备连接」分区（网口 · 常发流）。
import QtQuick
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("设备连接")

    PcapCard { net: root.device.net }
}
