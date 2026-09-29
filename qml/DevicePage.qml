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

RowLayout {
    id: page
    spacing: 0

    // ── 宿主（QmlDevicePage）在创建时注入的四样 ──
    required property var device      // DeviceBase*：分区的 QML 按名读它的属性、调它的槽
    required property var log         // DeviceLog*
    required property var sectionUrls // list<url>：右栏分区
    required property url chartsQml   // 绘图区那一份

    // ── **尺寸约定层层下传，中间不许兜底**（2026-09-29 用户定）──────────────────────
    // 旧的写法在这里立了三个"兜底数"（绘图最小 / 栏宽 / 两者之和），于是下面各层说什么都
    // 不重要了 —— 探针实测右栏内容向上报的是 **1 像素**，因为 Section 压根没写 implicitWidth。
    // 现在把链接通，三个数一并删除：
    //   窗口 ← 顶层纵向布局 ← 页面栈 ← **本页这个 RowLayout** ← 绘图 Loader / 右栏 ScrollView
    //        ← 右栏的纵向布局 ← 各分区 Section ← 分区里的子布局 ← 控件 / 图元件
    // **本页的根从 Item 换成 RowLayout**：从前是 Item 里套一个 anchors.fill 的 RowLayout，
    // 而**锚定不是布局** —— 没有人会去问一个被锚定的布局"你要多宽"，链在这里断一次。
    // 根本身就是布局，Loader 便会把它的 implicitWidth 原样转报给上面的 StackLayout。

    // ── 左：绘图区 ──
    // **本页不摆图**：几张、各叫什么名、每张图的画布与控件条怎么排，全在官邸自己那份 QML 里。
    // **不设 minimumWidth**：图要多宽由图自己说 —— Loader 转报官邸那份 QML 的
    // implicitWidth，那份又转报 ChartHolder，ChartHolder 转报 QuickChartItem 的
    // setImplicitSize（两侧刻度留白 + 一块还算能看的画布）。本层一个数都不该有。
    Loader {
        Layout.fillWidth: true
        Layout.fillHeight: true
        // required property 只能这么注入：先给初值再加载
        Component.onCompleted: setSource(page.chartsQml, { "device": page.device })
    }

    Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

    // ── 右栏：分区自上而下 + 日志垫底，整栏一起滚 ──
    ScrollView {
        id: rail
        Layout.fillHeight: true
        // ── **栏宽由栏里的内容说了算，本层不设数**（2026-09-29 用户定）──────────────
        // needed = 内容要多宽 + 竖直滚动条那一条。min == preferred == max ⇒ 本栏是刚体，
        // 压缩的代价全由绘图区担；绘图区自己也只转报图的自然宽度，于是整条链上没有一个
        // 兜底数，最末端那句话（QuickChartItem 的 setImplicitSize / 各控件的 implicitWidth）
        // 一路传到窗口的 minimumWidth。
        // **前提是没人虚报**：换行说明文字与"等宽平分"那几处已各自钉了 preferredWidth
        // （往大报会顶宽窗口，往小报会让内容被挤）。虚报的代价现在是**看得见的**——
        // 探针把栏宽与内容宽并排印出来，两个数对不上就是有人在说谎。
        readonly property real needed: column.implicitWidth + 16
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

            // ⚠探针（2026-09-29；定位完 grep "⚠探针" 删）。钉 preferredWidth: 1 是为了
            // 它自己不参与 implicitWidth 的计算——否则这行字就成了它自己要测的那个量。
            Label {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                elide: Text.ElideRight
                color: "orange"
                font.pointSize: 8
                text: "⚠栏" + rail.width.toFixed(0) + " 视" + rail.availableWidth.toFixed(0)
                      + " 内容" + column.implicitWidth.toFixed(0)
                      + " 页" + page.implicitWidth.toFixed(0)
            }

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
