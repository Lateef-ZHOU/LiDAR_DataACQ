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
    // ⚠实验（2026-09-29）：原值 480 ⇒ 页最小 881 < 标签栏 1087，窗口最小值一直由标签栏说了算，
    // 「页面能不能顶住窗口」这条链**从没被真正考验过**。抬到 800 ⇒ 页最小 1201 > 1087，
    // 若标题栏的「最小」跟着变成 1221（= 20 留白 + 1201），即证明这条链是通的。
    // 验完按观感回调（480 是「再窄图就没法看了」的估计值）。
    readonly property real chartMinWidth: 800
    readonly property real railWidth: 400     // 右栏：**定宽刚体**，见下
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
            // ── **右栏是定宽刚体**（2026-09-29 第四轮定案）──────────────────────────────
            // 四轮的账，前三轮都错在同一处——**我一直在页面内部找办法，而窗口的最小尺寸根本
            // 不归页面管**：Qt Quick Layouts 对"窗口里最顶层的那个 layout"会自己调
            // setMinimumSize，我往 win.minimumWidth 上写的那一笔被它覆盖。真正的断点在
            // StackLayout：每页的 Loader 没声明 Layout.minimumWidth，栈遂报 0（见 Workbench.qml）。
            //   一轮：只给 minimumWidth ⇒ 还是会压，只是晚一点切；
            //   二轮：钉成定宽 ⇒ 本栏不压了，但窗口照压，于是本栏被挤出窗口右边；
            //   三轮：宽度改由 column.implicitWidth 算 ⇒ **更糟**，SaveSection 那个装完整路径的
            //         TextField 没有 preferredWidth，它的 implicitWidth 就是整条路径的文字宽，
            //         于是一条长路径能决定窗口该多宽，本栏直接撑出屏幕。
            // 本轮：本栏定宽（min == preferred == max），**同时把 Workbench 那一环接通**。
            // 于是窗口的最小宽度 = max(标签栏, 绘图区下限 + 1 + 本栏)，由 Qt 自己算、自己设。
            // 用户的两条原则至此各归其位：① 本栏不被压 ⇒ 不切控件；② 压到头由窗口拒绝。
            //
            // 400 仍是个**设计决定**而非测量值：本栏是表单列，栏内每个元件都得能在 400 里
            // 收得住（fillWidth + preferredWidth + elide / 折行）。收不住的是那个元件的 bug，
            // 一眼就能看见——而不是像三轮那样，让它悄悄把整个窗口顶宽。
            Layout.minimumWidth: page.railWidth
            Layout.preferredWidth: page.railWidth
            Layout.maximumWidth: page.railWidth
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
                          + " 页最小" + page.minimumPageWidth.toFixed(0)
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
}
