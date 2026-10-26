import QtQuick
import Lidar.UI
import Lidar.Charts
import QtQuick.Controls

ApplicationWindow {
    id: root
    required property var charts
    required property var gimbal
    required property var gimbalCharts
    width: 1100
    height: 760
    visible: true
    title: "虚拟采集卡 Surface 验证"
    // 绘图专项使用轻量官邸；完整官邸链另由 Workbench 检查覆盖。
    function worldHistory(gimbal, begin, end) { return gimbal.worldHistory(begin, end) }
    QtObject {
        objectName: "gimbalModule"
        function worldHistory(begin, end) {
            return historyLoader.item ? historyLoader.item.worldHistory(begin, end) : undefined
        }
    }
    QtObject {
        id: arrivalCapture
        objectName: "arrivalCapture"
        property var at
        property var profile
    }
    Connections {
        target: root.gimbal
        function onAnglesReady(at, pan, tilt, azimuth, elevation) { arrivalCapture.at = at }
    }
    Connections {
        target: root.charts.properties.device
        function onProfileReady(profile) { arrivalCapture.profile = profile }
    }
    // 非整倍数的时间窗用于核对 C++ 与 QML 创建配置的行为。
    Item {
        visible: false
        Loader {
            id: historyLoader
            objectName: "angleHistoryLoader"
            active: false // 时间边界夹具会发送乱序人工时刻，结束后再创建在线采样图。
            Component.onCompleted: setSource(root.gimbalCharts.source, root.gimbalCharts.properties)
        }
        AngleChartItem {
            objectName: "configurationAngle"
            width: 800; height: 400
            configuration: ({ windowSeconds: 14, intervalSeconds: 3 })
        }
        WindBarbItem {
            objectName: "configurationBarb"
            width: 800; height: 400
            configuration: ({ heightBins: 2, windowSeconds: 14, columnSeconds: 3, maxHeight: 100 })
        }
    }
    Loader {
        anchors.fill: parent
        Component.onCompleted: setSource(root.charts.source, root.charts.properties)
        onLoaded: item.objectName = "charts"
    }
}
