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

    onItemChanged: holder.adopt()
    Component.onCompleted: holder.adopt()

    function adopt() {
        if (!item)
            return
        item.parent = holder
        item.anchors.fill = holder
    }
}
