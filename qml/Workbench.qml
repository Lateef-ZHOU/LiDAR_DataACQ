// Workbench —— 整个工作台的窗口：顶部合集栏 + 页面栈。
// Workbench/WorkbenchWindow.h（Widgets 版外壳）的对应物（2026-09-22 迁 QML，最后一块）。
//
// ============================================================
// 外壳的 QML 契约（C++ 侧见 include/Workbench/Workbench.h，**这里是唯一事实源**）
//
//   pages        list<{kind, name, sub, page(url), props}>  —— **恒定**，一次建好就不再变
//                kind = "device" | "task"，只用来决定它排在合集栏的哪一组
//                page/props 直接喂 Loader.setSource：页面那头是 required property，
//                少一样都起不来，拼错名字当场报错而不是静默空白
//   statuses     list<{state, tip}>，**与 pages 逐项对位**；每次重扫换一份
//   currentPage  读写
//
// **两份名单为什么要分开**：`pages` 一变，下面那个 Repeater 就重建委托——页面连同里头的
// VTK 管线会被拆了重搭。而状态是每次设备喊话都要刷的。分开之后，刷状态碰不到页面身份。
// ============================================================
//
// **本窗口不认识设备，也不认识任务**：它只会摆标签、按下标切页、把 props 原样倒给 Loader。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

ApplicationWindow {
    id: win

    required property var workbench

    visible: true
    width: 1440
    height: 900
    x: Screen.width / 2 - width / 2
    y: Screen.height / 2 - height / 2
    title: qsTr("LiDAR 数据采集系统 V7.00")

    ColumnLayout {
        id: col
        anchors.fill: parent
        spacing: 0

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
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            spacing: 8

            // 一组标签。**两个 Repeater 跑同一份 pages、各自按 kind 过滤**：
            // 不可见的项 RowLayout 本来就不占位，于是不必在 C++ 那头分两份名单。
            component Group: Repeater {
                id: group
                required property string kind
                model: win.workbench.pages
                delegate: CollectionTab {
                    required property int index
                    required property var modelData
                    visible: modelData.kind === group.kind
                    name: modelData.name
                    sub: modelData.sub
                    status: win.workbench.statuses[index] ?? ({})
                    current: win.workbench.currentPage === index
                    onClicked: win.workbench.currentPage = index
                }
            }

            Label { text: qsTr("设备"); color: palette.placeholderText }
            Group { kind: "device" }

            Rectangle { implicitWidth: 1; Layout.fillHeight: true; Layout.topMargin: 4; Layout.bottomMargin: 4; color: palette.mid }

            Label { text: qsTr("任务"); color: palette.placeholderText }
            Group { kind: "task" }

            Item { Layout.fillWidth: true } // 把标签顶到左边
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: palette.mid }

        // ══ 页面栈：每页一个 Loader，**全部常驻** ════════════════════════════
        // 不用 `active: index === currentPage` 之类的按需加载：切走就卸，等于把那台设备的
        // 图表（含 VTK 管线）拆了重搭，而且借出去的 item 要反复摘还。页面留着最省心。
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
                }
            }
        }
    }
}
