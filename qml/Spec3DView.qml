// Spec3DView —— 3D 功率谱：上面一块 VTK 画布，下面一条控件条（距离门 / 频率值 / 功率谱范围 / 颜色图）。
//
// 两件只有这份 QML 能做的事：
//   · **主题**：QQuickItem 没有 QPalette，底色与前景得由这一层推给它（VTK 那边要连 alpha 一起设，
//     见 VTK3DBase.h 的 Spec3DItem 类注）。
//   · **可见性**：页面没显示时整个场景不渲染，C++ 那头看不出来（QQuickItem::isVisible 说的是
//     另一回事），所以由这里把"看得见了没"告诉它，好让它补推最近一帧。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var chart
    spacing: 4

    ChartHolder { item: root.chart.item }

    // 控件条：距离门 / 频率值 / 功率谱范围 / 颜色图 —— 四样全已摊平，本图表再无参数对象。
    // ⚙**范围输入框不做成一个控件**（2026-09-29 用户裁定）：它本来就是两个框，
    // "下限不得超过上限"这条约束**由使用处自己接**——两个 validator 互相咬住对方的当前值即可。
    // 抽成模板反而把"约束"这件本该随处而异的事固化了：这里要 lo ≤ hi，
    // 而铭辰的水平扇扫**恰恰不要**（水平是环面，150° → 30° 是合法的反向扫）。
    //
    // **两个框用 RealField 而不是 IntField**：值是整数，但量程到 10¹³，
    // 装不进 `IntValidator` 的 32 位口；`decimals: 0` 的 DoubleValidator 才够宽。
    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        FieldStrip.Col {
            label: qsTr("距离门范围")
            Layout.preferredWidth: 200
            RangeSliderField { Layout.fillWidth: true
                               from: root.chart.rowLo; to: root.chart.rowHi
                               lower: root.chart.rowLower; upper: root.chart.rowUpper
                               onCommitted: function (lo, hi) { root.chart.setRowRange(lo, hi) } }
        }
        FieldStrip.Col {
            label: qsTr("频率值范围")
            Layout.preferredWidth: 200
            RangeSliderField { Layout.fillWidth: true
                               from: root.chart.colLo; to: root.chart.colHi
                               lower: root.chart.colLower; upper: root.chart.colUpper
                               onCommitted: function (lo, hi) { root.chart.setColRange(lo, hi) } }
        }

        FieldStrip.Col {
            label: qsTr("功率谱范围")
            Layout.preferredWidth: 220 // 两个框，占两列的宽
            // 下限的上界 = 当前上限，上限的下界 = 当前下限：**谁都越不过谁**，而**相等是允许的**
            // ——lo == hi 正是"自适应、不钳"那一档，不能把它挡在外面。
            // 越界的输入连 acceptableInput 都过不了，失焦即还原（ValueField 自带），这里不写判断。
            // 代价与旧版 C++ 一致：要把 [10,60] 挪到 [70,90]，得先抬上限再抬下限。
            RealField {
                id: valLo
                Layout.fillWidth: true
                decimals: 0
                minimum: root.chart.valMin; maximum: valHi.value
                value: root.chart.valLo
                onCommitted: function (v) { root.chart.valLo = v }
            }
            RealField {
                id: valHi
                Layout.fillWidth: true
                decimals: 0
                minimum: valLo.value; maximum: root.chart.valMax
                value: root.chart.valHi
                onCommitted: function (v) { root.chart.valHi = v }
            }
        }

        FieldStrip.Col {
            label: qsTr("颜色图")
            ChoiceField { Layout.fillWidth: true
                          model: root.chart.colorMapOptions
                          value: root.chart.colorMapIndex
                          onCommitted: function (i) { root.chart.colorMapIndex = i } }
        }
    }

    Component.onCompleted: {
        root.chart.applyTheme(palette.windowText, palette.base)
        root.chart.setVisibleToUser(root.visible)
    }
    onVisibleChanged: root.chart.setVisibleToUser(root.visible)
    Connections {
        target: root.palette
        function onChanged() { root.chart.applyTheme(root.palette.windowText, root.palette.base) }
    }
}
