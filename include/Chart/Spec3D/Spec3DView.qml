// 验收期保留的 VTK 对照图；只提供 Z 范围。
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var chart
    spacing: 4

    ChartHolder { item: root.chart.item }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("功率谱范围")
            Layout.preferredWidth: 220 // 两个框，占两列的宽
            RealField {
                id: valLo
                Layout.fillWidth: true
                decimals: 6
                formatValue: function(v) { return v.toFixed(6).replace(/\.?0+$/, "") }
                minimum: root.chart.valMin; maximum: valHi.value
                value: root.chart.valLo
                onCommitted: function (v) { root.chart.valLo = v }
            }
            RealField {
                id: valHi
                Layout.fillWidth: true
                decimals: 6
                formatValue: function(v) { return v.toFixed(6).replace(/\.?0+$/, "") }
                minimum: valLo.value; maximum: root.chart.valMax
                value: root.chart.valHi
                onCommitted: function (v) { root.chart.valHi = v }
            }
        }


    }

    Component.onCompleted: root.chart.setVisibleToUser(root.visible)
    onVisibleChanged: root.chart.setVisibleToUser(root.visible)
}
