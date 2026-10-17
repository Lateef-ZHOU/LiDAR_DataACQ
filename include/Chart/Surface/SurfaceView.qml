// 高度面控制页：固定配色、完整 X/Y 数据域，Z 两端相等表示全范围。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var chart
    spacing: 4
    SurfaceViewport { chart: root.chart }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("功率谱范围")
            Layout.preferredWidth: 220
            RealField {
                id: lower
                Layout.fillWidth: true
                decimals: 6
                formatValue: function(v) { return v.toFixed(6).replace(/\.?0+$/, "") }
                minimum: root.chart.valMin; maximum: upper.value
                value: root.chart.valLo
                onCommitted: function(v) { root.chart.valLo = v }
            }
            RealField {
                id: upper
                Layout.fillWidth: true
                decimals: 6
                formatValue: function(v) { return v.toFixed(6).replace(/\.?0+$/, "") }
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
            label: qsTr("功率谱 3D")
            Label { text: qsTr("固定配色；量程两端相等时自适应") }
        }
    }
}
