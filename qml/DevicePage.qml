// DevicePage —— 一台设备的页面。Workbench/DevicePage.h 的 QML 对应物。
//
// 布局照旧：[ 绘图区 | 右栏：分区自上而下 + 日志垫底，整栏滚动 ]
//
// **本页仍然不认识型号，也不认识族**：左右两边都只是 .qml 的 URL——
// 右栏是一串（族层定套数、官邸填内容），绘图区是一份（官邸自己摆，它才知道有几张、各叫什么名）。
// 本页只给地方、注入 device，剩下的一概不管。设备页不知道任务——这里只有本台设备自己的事。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Item {
    id: page

    // ── 宿主（QmlDevicePage）在创建时注入的四样 ──
    required property var device      // DeviceBase*：分区的 QML 按名读它的属性、调它的槽
    required property var log         // DeviceLog*
    required property var sectionUrls // list<url>：右栏分区
    required property url chartsQml   // 绘图区那一份

    // ── 本页的最小宽度：绘图区 + 分隔线 + 右栏，三者相加 ────────────────────────────
    // 窗口的 minimumWidth 读的就是它（Workbench.qml 逐页取 max）。**放在页面里而不是窗口里**：
    // 窗口不认识页面的布局，这个数只有本页算得出；写到窗口去就成了第二份账，改了这边忘那边。
    readonly property real chartMinWidth: 480 // 绘图区：再窄图就没法看了
    readonly property real railMinWidth: 320  // 右栏：参数行的"标签 + 输入框"排得下
    readonly property real minimumPageWidth: chartMinWidth + 1 + railMinWidth

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ── 左：绘图区 ──
        // **本页不摆图**：几张、各叫什么名、每张图的画布与控件条怎么排，全在官邸自己那份 QML 里。
        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: page.chartMinWidth
            // required property 只能这么注入：先给初值再加载
            Component.onCompleted: setSource(page.chartsQml, { "device": page.device })
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

        // ── 右栏：分区自上而下 + 日志垫底，整栏一起滚 ──
        ScrollView {
            id: rail
            Layout.fillHeight: true
            Layout.preferredWidth: 400
            // **右栏有底线**（2026-09-29 用户报：压窗口时绘图先缩，缩到头之后就从右边开始吞 UI）。
            // 病根是本栏只声明了 preferredWidth：Layout 允许它一路缩到 0，于是控件被从右边切掉。
            // 有了下限，两边就都缩不动了——真正的止损点在窗口的 minimumWidth（见 Workbench.qml），
            // 而那个值正是由本栏与绘图区两个下限加出来的。
            Layout.minimumWidth: page.railMinWidth
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: parent.width
                // 高度随内容走。**昨天这里是 `Math.max(implicitHeight, rail.availableHeight)`**，
                // 那是为了给日志的"弹簧"造出可分配的剩余高度——而弹簧已随之作废（可滚容器里
                // 本就没有"剩余高度"这个量，见 LogSection.qml 头注）。
                height: implicitHeight
                spacing: 8

                Repeater {
                    model: page.sectionUrls
                    delegate: Loader {
                        required property url modelData
                        Layout.fillWidth: true
                        // required property 只能这么注入：先给初值再加载
                        Component.onCompleted: setSource(modelData, { "device": page.device })
                    }
                }

                // 高度随内容走（环只有 50 条，见 LogSection.qml 头注）。
                LogSection { Layout.fillWidth: true; log: page.log }
            }
        }
    }
}
