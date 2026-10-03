// GimbalCharts —— 云台的绘图区：就一张角度时间窗，铺满即可。**住族层**（两台云台一样）。
import QtQuick
import QtQuick.Layouts
import Lidar

AngleChartView {
    required property var device
    chart: device.angleChart
}
