// Workbench —— 整个工作台的窗口：顶部合集栏 + 页面栈。
//
// ============================================================
// 外壳的 QML 契约（C++ 侧见 include/UI/Workbench/Workbench.h，**这里是唯一事实源**）
//
//   pages        list<{kind, name, subtitle, page(url), props}>  —— **恒定**，一次建好就不再变
//                kind = "device" | "task"，只用来决定它排在合集栏的哪一组
//                page/props 直接喂 Loader.setSource：页面那头是 required property，
//                少一样都起不来，拼错名字当场报错而不是静默空白
//   statuses     list<{state, tip}>，**与 pages 逐项对位**，从出生起就齐（C++ 先扫一遍再建树）；每次重扫换一份
//                state = "running" | "locked" | "open" | "off"（任务那项只有 running / off，设备各项是其余三个）
//                tip   = 悬停那行字（设备：主名称 · 副名称 · 状态；任务：任务名 · 运行中 / 空闲），恒非空
//   currentPage  读写
//
// **两份名单为什么要分开**：`pages` 一变，下面那个 Repeater 就重建委托——页面连同里头的
// 绘图资源会被拆了重搭。而状态是每次设备喊话都要刷的。分开之后，刷状态碰不到页面身份。
// ============================================================
//
// **本窗口不认识设备，也不认识任务**：它只会摆标签、按下标切页、把 props 原样倒给 Loader。
// 嵌套组件（inline component / delegate）直接引用外层 id：Bound 把"绑定到定义处的作用域"写明，qmllint 才不报
// 未限定访问。代价：delegate 的模型数据一律走 required property（本文件已如此），不再有隐式注入的 index / modelData。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: win

    required property var workbench

    visible: true
    title: qsTr("LiDAR 数据采集系统 %1").arg(Qt.application.version) // 版本号来自 CMake 的 project(VERSION)，经 applicationVersion 交进来

    // 默认大小：高度按**可用桌面区**夹一下（减掉任务栏），写死 900 会让窗口有一截压在任务栏
    // 底下。留 60 的余量，居中后上下各空 30。
    //
    // **`desktopAvailableWidth` 与 `desktopAvailableHeight` 不是一个尺度的东西**（本机实测：
    // 单屏 1707×960，avail 报 4267×912）：`desktopAvailable*` 是**整个虚拟桌面**可用区的并集
    // ——两块屏并排，宽跨了两块，高却因为等高而恰好等于单屏。所以**横向要用 `Screen.width`**，
    // 拿 avail 的宽去算居中会把窗口推到第二块屏上。
    width: Math.min(1440, Screen.width - 60)
    height: Math.min(900, Screen.desktopAvailableHeight - 60)

    // ── 窗口最小宽度：**必须自己写** ────────────
    // **Qt Quick 的 layout 不碰 Window 的最小尺寸**（那是 QWidget 那套 QLayout 的行为，QML 这边只在
    // Layout 与 Layout 之间传尺寸提示，传到窗口就断了）。实测：不写这一笔，窗口能一路压到 186 px。
    //
    // 两个来源取大：
    //   · 标签栏排满要多宽（bar.implicitWidth —— RowLayout 的 implicit 是各标签之和）；
    //   · 当前所有页面里要求最高的那个（各页自报 minimumPageWidth，见下面的 Loader）。
    // 再加上 ColumnLayout 四周那圈留白。**单调取 max**：页面全部常驻、从不卸载。
    property real pageMinWidth: 0
    minimumWidth: 2 * col.anchors.margins + Math.max(bar.implicitWidth, pageMinWidth)
    // 不设 minimumHeight：右栏自己会滚，纵向压不出"吞控件"那种事。

    // **摆位只做一次，不能写成绑定**：x / y 若绑在 width / height 上，用户一最大化，
    // height 变了就把 y 重算一遍 —— 于是最大化之后顶上空出一条。看着像布局 bug，
    // 其实是那条绑定还活着，在跟窗口管理器抢位置。
    Component.onCompleted: {
        x = Screen.virtualX + (Screen.width - width) / 2
        y = Screen.virtualY + (Screen.desktopAvailableHeight - height) / 2
    }

    ColumnLayout {
        id: col
        anchors.fill: parent
        // **四周留白**（用户定）：控件不许贴着窗口边，上下左右各留一圈。
        // **只在这一处给**：页面那头（设备页 / 任务页）因此不必各自重复，将来新加的页也自动有；
        // 分隔线跟着一起缩进，看着才像是有意为之，而不是没画到头。
        anchors.margins: 10
        spacing: 6

        // ══ 合集栏：两组（设备 / 任务），点哪个切到哪一页 ═══════════════════════
        // 新增设备 / 任务的入口还没有——不留点了没反应的按钮。
        // **`Layout.fillHeight: false` 非写不可**：QQuickLayouts 里「Layout 套 Layout」时，
        // 内层那个的 fillWidth / fillHeight **默认就是 true**（普通 Item 默认才是 false）。
        // 不写这一行，合集栏会和下面的页面栈平分整扇窗的高度——实测它吃掉 873 px、页面栈只剩 14 px，
        // 表现是"合集栏浮在窗口正中、页面区一片空白"，**不报错、不警告**。
        RowLayout {
            id: bar
            Layout.fillWidth: true
            Layout.fillHeight: false
            spacing: 4

            // children 随委托创建更新；自然宽度不依赖分配宽度，避免尺寸反馈。
            readonly property real tabWidth: {
                let widest = 0
                for (const child of bar.children) {
                    if (child instanceof CollectionTab)
                        widest = Math.max(widest, child.implicitWidth)
                }
                return Math.ceil(widest)
            }

            // 一组标签。**两个 Repeater 跑同一份 pages、各自按 kind 过滤**：
            // 不可见的项 RowLayout 本来就不占位，于是不必在 C++ 那头分两份名单。
            component Group: Repeater {
                id: group
                required property string kind
                model: win.workbench.pages
                delegate: CollectionTab {
                    required property int index
                    required property var modelData
                    Layout.minimumWidth: bar.tabWidth
                    Layout.preferredWidth: bar.tabWidth
                    Layout.maximumWidth: bar.tabWidth
                    visible: modelData.kind === group.kind
                    name: modelData.name
                    subtitle: modelData.subtitle
                    status: win.workbench.statuses[index]
                    current: win.workbench.currentPage === index
                    onClicked: win.workbench.currentPage = index
                }
            }

            Label { text: qsTr("设备"); color: palette.placeholderText }
            Group { kind: "device" }

            Item { Layout.fillWidth: true; Layout.minimumWidth: 16 }

            Group { kind: "task" }
            Label { text: qsTr("任务"); color: palette.placeholderText }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: palette.mid }

        // ══ 页面栈：每页一个 Loader，**全部常驻** ════════════════════════════
        // 不用 `active: index === currentPage` 之类的按需加载：切走就卸，等于把那台设备的
        // 图表历史与绘图资源拆了重搭。页面常驻以保留历史和视角。
        StackLayout {
            id: stack
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: win.workbench.currentPage

            Repeater {
                model: win.workbench.pages
                delegate: Loader {
                    id: pageLoader
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // required property 只能这么注入：先给初值再加载
                    Component.onCompleted: setSource(modelData.page, modelData.props)
                    // **本页要多宽才不被压坏**——页面自己算（DevicePage / TaskPage 里的
                    // minimumPageWidth）。页面根是 Item + `anchors.fill` 的 RowLayout，
                    // **锚定会把最小尺寸的传播打断**（锚定不是布局，没人去问它要多小），而
                    // `Loader` 本身又是普通 Item、同样不转报 —— 断两次，所以只能显式报、显式收。
                    readonly property real pageMin:
                        item && item.minimumPageWidth !== undefined ? item.minimumPageWidth : 0
                    // 给 StackLayout 用（它会取各页 max，不让页面被栈挤扁）
                    Layout.minimumWidth: pageMin
                    // 给窗口用（Qt 不管这一段，见窗口那头的长注）
                    onPageMinChanged: win.pageMinWidth = Math.max(win.pageMinWidth, pageMin)
                    // **静默失败不许留着**：将来新加一页忘了报，表现是窗口把它压坏而不报错。
                    onLoaded: {
                        win.pageMinWidth = Math.max(win.pageMinWidth, pageMin)
                        if (!item || item.minimumPageWidth === undefined)
                            console.warn("[Workbench] 页面", modelData.page,
                                         "没有 minimumPageWidth —— 窗口不知道它最少要多宽，压缩时会切它的控件。"
                                         + "照 DevicePage.qml 的写法补一个 readonly property real minimumPageWidth。")
                    }
                }
            }
        }
    }
}
