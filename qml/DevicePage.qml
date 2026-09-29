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
    readonly property real railMinWidth: 400  // 右栏的**下限**；真实宽度由内容算出，见下面的 needed
    readonly property real minimumPageWidth: chartMinWidth + 1 + rail.needed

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
            // ── **右栏宽度由内容说了算，且不参与压缩**（2026-09-29 第三轮）────────────────
            // 用户两条原则：① **第一原则：禁止切控件**；② 压到内部控件的最小要求就
            // **连窗口一起拒绝再压**。三轮的账：
            //   第一轮只给 minimumWidth ⇒ 还是会压、只是晚一点切；
            //   第二轮钉成定宽 400 ⇒ 不压了，但 **400 这个数是我拍的**，内容要得更多，照切；
            //   本轮把"要多宽"的话语权交回内容：`needed`。
            // min == preferred == max == needed ⇒ **本栏是刚体**，窗口压缩的全部代价由绘图区
            // 承担；绘图区自己有下限，两者相加即窗口最小宽度（minimumPageWidth → Workbench.qml）。
            // 于是"内部控件说我到最小了、窗口就拒绝再压"这句话是**算出来的**，不是猜的。
            //
            // **前提：没人虚报 implicitWidth**。两类会虚报：
            //   · 换行说明文字——implicitWidth 是"整段不折行"的宽度，已各自钉 preferredWidth: 1；
            //   · `Layout.preferredWidth: 10` 那一批（ParamRow 的输入框、ParamStrip 的等宽列、
            //     GimbalSection 的四个读数）——那是"平分右半边、别让内容撑宽"的写法，**往小了报**。
            //     所以 needed 取 railMinWidth 兜底，不让它塌下去。
            // 万一算出来的 needed 远大于 railMinWidth，说明**某个元件在虚报（往大了报）**，
            // 去把那一个钉住即可——宁可窗口宽一点，也不切控件。
            readonly property real needed: Math.max(page.railMinWidth, column.implicitWidth + 16)
            Layout.minimumWidth: needed
            Layout.preferredWidth: needed
            Layout.maximumWidth: needed
            // 内容正好等于视口宽 ⇒ 不需要横向滚，也不会有东西越界。
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                id: column
                // **不是 parent.width**：ScrollView 里的 parent 是 Flickable，它的宽**含**竖直
                // 滚动条那一条；按它铺，最右边一竖条内容就压在滚动条底下看不见了。
                // （needed 里那个 +16 就是给这条滚动条留的位置。）
                width: rail.availableWidth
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
