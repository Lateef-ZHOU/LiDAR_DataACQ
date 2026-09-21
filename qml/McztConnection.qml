// McztConnection —— 铭辰云台的「设备连接」分区（网口 · 200 Hz 回显）。官邸自己的 QML。
//
// 本台用的是三台网口设备共用的那张表（PcapCard），所以这份文件只剩一行——
// 官邸自己的 QML **不等于官邸得自己重写一遍**，共用的就共用。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    title: qsTr("设备连接")

    PcapCard { net: root.device.net }
}
