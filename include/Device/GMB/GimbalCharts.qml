import QtQuick

AngleChartItem {
    id: root
    required property var device
    configuration: device.angleConfiguration
    Connections {
        target: root.device
        function onAnglesReady(time, pan, tilt, azimuth, elevation) {
            root.append(time, pan, tilt, azimuth, elevation)
        }
    }
}
