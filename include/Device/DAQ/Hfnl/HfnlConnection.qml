// HfnlConnection —— 国实采集卡的「设备连接」分区（网口 · HOM / CDL）。
// 用三台网口设备共用的那张表。
import QtQuick
import QtQuick.Layouts
import Lidar

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备连接")

    PcapCard { net: root.device.net }
}
