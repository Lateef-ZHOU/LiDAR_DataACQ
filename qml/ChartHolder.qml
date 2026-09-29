// ChartHolder —— 把 C++ 造的绘图 item 挂进 QML 场景，铺满本格。
//
// **只是换 parent**：图表归设备值持有（它们是官邸的成员），QML 这边不得删。
// 由 `Workbench` 的析构在拆 QML 树**之前**把它们摘还——否则 QML 的父子链会把设备的成员删掉。
import QtQuick
import QtQuick.Layouts

Item {
    id: holder
    required property var item
    Layout.fillWidth: true
    Layout.fillHeight: true
    // **转报图自己的自然尺寸**（2026-09-29）：本件是"图"这条链的最后一站，本身无主张，
    // 只把叶子（QuickChartItem::setImplicitSize）说的话原样往上递。
    // 不写这两行，本件就报 0 —— 上面各层便只好各自拍一个数兜底，那正是要根除的。
    implicitWidth: item ? item.implicitWidth : 0
    implicitHeight: item ? item.implicitHeight : 0

    onItemChanged: holder.adopt()
    Component.onCompleted: holder.adopt()

    function adopt() {
        if (!item)
            return
        item.parent = holder
        item.anchors.fill = holder
    }
}
