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
    readonly property real railWidth: 400     // 右栏：**定宽刚体**，见下（提示词 120 + 输入框）
    readonly property real minimumPageWidth: chartMinWidth + 1 + railWidth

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
            // ── **右栏宽度写死，不参与压缩**（2026-09-29 第二轮）─────────────────────────
            // 上一版只给了 minimumWidth，仍然不够：**只要右栏还会被压，控件就还会被切**
            // ——表单有它的自然宽度（提示词 120 + 输入框），压下去没有别的表达方式。
            // 用户的两条原则：① **第一原则：禁止切控件**；② 压到内部控件的最小要求就
            // **连窗口一起拒绝再压**。落成结构就是这一行：min == preferred == max ⇒
            // 本栏是刚体，窗口压缩的全部代价由绘图区承担，而绘图区自己也有下限（见上），
            // 两个下限相加就是窗口的最小宽度（minimumPageWidth → Workbench.qml）。
            Layout.minimumWidth: page.railWidth
            Layout.preferredWidth: page.railWidth
            Layout.maximumWidth: page.railWidth
            // **兜底：宁可横向滚，也不许切**（第一原则的最后一道）。万一将来某块分区的自然
            // 宽度超过本栏，contentWidth 就跟着内容走、横条按需出现，而不是把控件切掉。
            // 前提是没人虚报 implicitWidth ——换行说明文字已各自钉了 Layout.preferredWidth: 1，
            // 否则它们"整段不折行"的宽度会把这里顶爆。
            // （方向：column 定宽 → contentWidth 跟着它；**不能反过来**，反过来就是绑定环。
            //   横条的出现只影响 availableHeight，不影响宽，所以这条链是收敛的。）
            contentWidth: column.width
            ScrollBar.horizontal.policy: ScrollBar.AsNeeded

            ColumnLayout {
                id: column
                // **不是 parent.width**：ScrollView 里的 parent 是 Flickable，它的宽**含**竖直
                // 滚动条那一条；按它铺，最右边一竖条内容就压在滚动条底下看不见了。
                // 取 max 则是上面说的兜底：内容真比视口宽就按内容铺，让横条去解决，绝不切。
                width: Math.max(rail.availableWidth, implicitWidth)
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
