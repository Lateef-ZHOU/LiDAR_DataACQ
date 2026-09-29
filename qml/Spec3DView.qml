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

    // 尚未摊平的那两个（距离门 / 频率值，范围滑块族）仍走 ParamRow；摆法与 ParamStrip 的委托一字不差。
    // **内联组件只能声明在文件的根对象里**，故放这儿而不是下面那条 RowLayout 里。
    component Param: ParamRow {
        labelAbove: true
        Layout.fillWidth: true
        Layout.preferredWidth: 110
        Layout.alignment: Qt.AlignTop
    }

    ChartHolder { item: root.chart.item }

    // 控件条：距离门 / 频率值（范围滑块，尚未摊平）+ 功率谱范围（已摊平）+ 颜色图。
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

        Param { param: root.chart.row }
        Param { param: root.chart.col }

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
