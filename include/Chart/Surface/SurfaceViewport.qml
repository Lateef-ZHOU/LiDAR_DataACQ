// 窗口状态属于控制层：有效可见、已挂入窗口且未最小化时才推最新原谱与量程。
import QtQuick

ChartHolder {
    id: root
    required property var chart
    item: root.chart.item
    readonly property bool presenting: visible && Window.window !== null
        && Window.window.visible && Window.window.visibility !== Window.Minimized
    function presentLatest(): void {
        if (presenting) chart.present()
    }
    onPresentingChanged: presentLatest()
    Component.onCompleted: presentLatest()
    Connections {
        target: root.chart
        function onDataChanged(): void { root.presentLatest() }
        function onRangeChanged(): void { root.presentLatest() }
    }
}
