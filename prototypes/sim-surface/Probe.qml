import QtQuick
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
            objectName: "angleHistoryLoader"
            active: false // 独立图表寿命检查结束后，再创建实采使用的唯一历史源。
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
