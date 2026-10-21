// DevicePage —— 顶层装配一台设备的完整页面，官邸只交付业务分区与图表模板。
//
// 布局：[ 绘图区 | 右栏：分区自上而下 + 日志垫底，整栏滚动 ]
//
// **本页不认识型号，也不认识族**：
// 右栏是一串（族层定套数、官邸填内容），绘图区是一份（官邸自己摆，它才知道有几张、各叫什么名）。
// 绘图区与右栏分区都携带完整创建参数；本页按模板装配。
// 嵌套组件（inline component / delegate）直接引用外层 id：Bound 把"绑定到定义处的作用域"写明，qmllint 才不报
// 未限定访问。代价：delegate 的模型数据一律走 required property（本文件已如此），不再有隐式注入的 index / modelData。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Item {
    id: page

    // ── 宿主（Workbench.qml 的页 Loader）在创建时注入的三样 ──
    required property var device      // 日志源所属设备
    required property var sectionTemplates // 右栏分区的 source / properties
    required property var charts      // 官邸提供的 source / properties

    // ── 本页的最小宽度：绘图区 + 分隔线 + 右栏，三者相加 ────────────────────────────
    // 窗口的 minimumWidth 读的就是它（Workbench.qml 逐页取 max）。**放在页面里而不是窗口里**：
    // 窗口不认识页面的布局，这个数只有本页算得出；写到窗口去就成了第二份账，改了这边忘那边。
    // 480 是「再窄图就没法看了」的估计值。眼下它轮不到出场：本页最小 881，比标签栏排满的宽度
    //（实测约 1087）还窄，窗口的最小宽度实际由标签栏说了算；标签栏精简之后才由这个数顶住窗口。
    readonly property real chartMinWidth: 480
    readonly property real minimumPageWidth: chartMinWidth + 1 + rail.railWidth // 右栏定宽，数在 Rail 里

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
            Component.onCompleted: setSource(page.charts.source, page.charts.properties)
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

        // ── 右栏：分区自上而下 + 日志垫底，整栏一起滚（Rail，与任务页共用）──
        Rail {
            id: rail
            logSource: page.device.logSource

            Repeater {
                model: page.sectionTemplates
                delegate: Loader {
                    required property var modelData
                    Layout.fillWidth: true
                    // required property 只能这么注入：先给初值再加载
                    Component.onCompleted: setSource(modelData.source, modelData.properties)
                }
            }
        }
    }
}
