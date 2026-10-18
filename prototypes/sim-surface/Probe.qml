import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: root
    required property var device
    width: 1100
    height: 760
    visible: true
    title: "虚拟采集卡 Surface 验证"
    // 非整倍数的时间窗用于核对 C++ 与 QML 创建配置的行为。
    Item {
        visible: false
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
    SimCardCharts {
        objectName: "charts"
        anchors.fill: parent
        device: root.device
    }
}
