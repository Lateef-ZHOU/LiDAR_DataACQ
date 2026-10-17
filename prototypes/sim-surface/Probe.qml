import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: root
    required property var device
    width: 1100
    height: 760
    visible: true
    title: "虚拟采集卡 Surface 验证"
    SimCardCharts {
        objectName: "charts"
        anchors.fill: parent
        device: root.device
    }
}
