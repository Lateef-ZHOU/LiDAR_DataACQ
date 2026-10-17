// Beta 谱图：同一份虚拟采集谱的另一种显示，量程独立设置，默认自适应。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var chart
    spacing: 4
    ChartHolder { item: root.chart.item }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("功率谱范围")
            Layout.preferredWidth: 220
            RealField {
                id: lower
                Layout.fillWidth: true
                decimals: 0
                minimum: root.chart.valMin; maximum: upper.value
                value: root.chart.valLo
                onCommitted: function(v) { root.chart.valLo = v }
            }
            RealField {
                id: upper
                Layout.fillWidth: true
                decimals: 0
                minimum: lower.value; maximum: root.chart.valMax
                value: root.chart.valHi
                onCommitted: function(v) { root.chart.valHi = v }
            }
        }
        FieldStrip.Col {
            label: qsTr("视角")
            Button { text: qsTr("复位"); onClicked: root.chart.item.resetCamera() }
            Label { text: qsTr("左键旋转 · 滚轮缩放") }
        }
        FieldStrip.Col {
            label: qsTr("Surface · Beta")
            Label { text: qsTr("固定配色；量程两端相等时自适应") }
        }
    }
    Component.onCompleted: root.chart.setVisibleToUser(root.visible)
    onVisibleChanged: root.chart.setVisibleToUser(root.visible)
}
