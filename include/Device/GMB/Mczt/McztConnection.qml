// McztConnection —— 铭辰云台的「设备连接」分区（网口）。官邸自己的 QML。
//
// 本台用的是四台网口设备共用的那张表（PcapCard），所以这份文件只有一行——
// 官邸自己的 QML **不等于官邸得自己重写一遍**，共用的就共用。
import QtQuick
import Lidar

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备连接")

    PcapCard { net: root.device.net }
}
