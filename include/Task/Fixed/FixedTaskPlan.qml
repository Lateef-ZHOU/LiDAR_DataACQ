pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: section
    required property var task
    title: qsTr("波束计划")
    component PlanRow: FieldRow { labelWidth: 160 }
    PlanRow {
        label: qsTr("世界高度角（°）")
        RealField {
            Layout.fillWidth: true
            minimum: -180; maximum: 180
            value: section.task.elevation
            onCommitted: function (v) { section.task.elevation = v }
        }
    }
    PlanRow {
        label: qsTr("世界方位角（°）")
        RealField {
            Layout.fillWidth: true
            minimum: 0; maximum: 360
            value: section.task.azimuths[0]
            onCommitted: function (v) { section.task.setAzimuth(0, v) }
        }
    }
    TaskTimingFields { task: section.task }
}
