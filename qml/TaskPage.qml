// TaskPage —— 采集任务页。Workbench/TaskPage.h 那一半的皮（2026-09-22 迁 QML）。
//
// 布局与 Widgets 版一字不差：[ 波束罗盘 | 计划表 + 运行 ‖ 右栏：四块分区 + 日志垫底，整栏滚动 ]
//
// ============================================================
// 任务页的 QML 契约（C++ 侧见 include/Workbench/TaskPage.h，**这里是唯一事实源**）
//
//   参数对象（都按 ParamRow 的契约）
//     elevation / azimuth1..4 / settle / accum / save      log（DeviceLog*）
//     saveDir（读写，DirPicker 用）
//
//   可选设备
//     gimbalLabels  list<string>，**每条已带状态**（"视强云台 — 空闲"）——拉开就看全
//     gimbalIndex   读写
//     cards         list<{name, status, picked}> + setCardPicked(i, on)
//
//   任务形状与计划预览（NOTIFY planChanged）
//     shape 读写（0 单轴 / 1 循环四轴 / 2 蛇形四轴，与下面那个下拉框的下标一一对应）
//     beamCount / azimuths / planElevation / reachable / order / slipRing / planHint
//     planRows  list<{step, worldAz, worldEl, pan, tilt}>，**文字已排好**（界面不猜小数位）
//
//   运行（NOTIFY runChanged）
//     running / phaseText / beamText / deliveredText / scopeText / sinceText / currentBeam
//     + start() / stop()
// ============================================================
//
// **不做交互门控**（见记忆 feedback_no_ui_gating）：控件不因忙 / 未连接而变灰，
// 拒绝发生在设备那头并记一条日志。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Item {
    id: page

    // 宿主（QmlHost）创建时注入
    required property var task

    readonly property bool fourAxis: page.task.shape !== 0

    // ── 本页的最小宽度：主区 + 分隔线 + 右栏，三者相加 ──────────────────────────────
    // 窗口的 minimumWidth 读的就是它（Workbench.qml 逐页取 max）。**放在页面里而不是窗口里**：
    // 窗口不认识页面的布局，这个数只有本页算得出；写到窗口去就成了第二份账，改了这边忘那边。
    readonly property real mainMinWidth: 560 // 主区：罗盘 + 计划表两栏，比设备页的绘图区要宽
    readonly property real railMinWidth: 400 // 右栏的**下限**；真实宽度由内容算出，见下面的 needed
    readonly property real minimumPageWidth: mainMinWidth + 1 + rail.needed

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ══ 主区：罗盘 | 计划表 + 运行 ══════════════════════════════════════
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: page.mainMinWidth
            Layout.margins: 12
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.horizontalStretchFactor: 3
                spacing: 6

                Label { text: qsTr("波束罗盘"); font.bold: true }

                // **颜色从这儿绑进去**：QQuickItem 没有 QPalette，主题一变绑定自己会跟。
                // 任务色与"够不着"的红写死在 C++ 里——它们不随主题走。
                BeamCompass {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 300

                    azimuths: page.task.azimuths
                    elevation: page.task.planElevation
                    reachable: page.task.reachable
                    order: page.task.order
                    shape: page.task.shape
                    slipRing: page.task.slipRing
                    current: page.task.currentBeam

                    gridColor: palette.midlight
                    rimColor: palette.mid
                    dimColor: palette.placeholderText
                    inkColor: palette.windowText
                    baseColor: palette.base
                }

                Label {
                    Layout.fillWidth: true
                    text: page.task.planHint
                    wrapMode: Text.Wrap
                    Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
                    color: palette.placeholderText
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.horizontalStretchFactor: 2
                spacing: 6

                Label { text: qsTr("计划表"); font.bold: true }

                // 计划表：一行表头 + 每束一行。**五列等宽**，文字由 C++ 排好。
                // 四行的表用不上 TableView 那套（列宽同步、滚动、选择模型全用不着）。
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: palette.base
                    border.color: palette.mid
                    border.width: 1
                    radius: 4

                    component Cell: Label {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 10 // 五列等宽平分，不让内容撑宽
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 1
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: head.implicitHeight + 10
                            color: palette.alternateBase
                            RowLayout {
                                id: head
                                anchors.fill: parent
                                anchors.margins: 5
                                spacing: 4
                                Cell { text: qsTr("行进"); font.bold: true }
                                Cell { text: qsTr("世界方位"); font.bold: true }
                                Cell { text: qsTr("世界高度"); font.bold: true }
                                Cell { text: qsTr("云台水平"); font.bold: true }
                                Cell { text: qsTr("云台俯仰"); font.bold: true }
                            }
                        }

                        Repeater {
                            model: page.task.planRows
                            delegate: Rectangle {
                                required property int index
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: row.implicitHeight + 10
                                // 当前束点一层任务色的淡底（与罗盘同一支色）
                                color: index === page.task.currentBeam ? Qt.rgba(154 / 255, 91 / 255, 19 / 255, 0.16)
                                                                       : "transparent"
                                RowLayout {
                                    id: row
                                    anchors.fill: parent
                                    anchors.margins: 5
                                    spacing: 4
                                    Cell { text: modelData.step }
                                    Cell { text: modelData.worldAz }
                                    Cell { text: modelData.worldEl }
                                    Cell { text: modelData.pan }
                                    Cell { text: modelData.tilt }
                                }
                            }
                        }

                        Item { Layout.fillHeight: true } // 把行顶到上方
                    }
                }

                Label { text: qsTr("运行"); font.bold: true; Layout.topMargin: 6 }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 4

                    component Name: Label {
                        color: palette.placeholderText
                        Layout.preferredWidth: 70
                    }

                    Name { text: qsTr("状态") }
                    RowLayout {
                        spacing: 6
                        Layout.fillWidth: true
                        // ● 运行中是任务色、空闲是灰
                        Label {
                            text: "●"
                            color: page.task.running ? "#9A5B13" : palette.placeholderText
                        }
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: page.task.beamText ? page.task.beamText + " · " + page.task.phaseText
                                                     : page.task.phaseText
                        }
                    }

                    Name { text: qsTr("已采集") }
                    Label { Layout.fillWidth: true; text: page.task.deliveredText }

                    Name { text: qsTr("拿锁范围") }
                    Label { Layout.fillWidth: true; text: page.task.scopeText; wrapMode: Text.Wrap }
                    Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽

                    Name { text: qsTr("开始于") }
                    Label { Layout.fillWidth: true; text: page.task.sinceText }
                }
            }
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

        // ══ 右栏：四块分区自上而下 + 日志垫底，整栏一起滚 ═══════════════════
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

                // ── 任务设置 ──
                Section {
                    title: qsTr("任务设置")

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 4

                        Label { text: qsTr("类型"); Layout.preferredWidth: 120 }
                        ComboBox {
                            id: shapeBox
                            Layout.fillWidth: true
                            model: [qsTr("单轴"), qsTr("循环四轴"), qsTr("蛇形四轴")]
                            // **不给 currentIndex 写声明式绑定**：用户一选，Qt 把它当赋值、绑定当场断掉。
                            // 出生赋一次 + 接信号手动同步（与两个滑块同一条教训）。
                            Component.onCompleted: currentIndex = page.task.shape
                            onActivated: page.task.shape = currentIndex
                        }

                        Label { text: qsTr("云台"); Layout.preferredWidth: 120 }
                        ComboBox {
                            id: gimbalBox
                            Layout.fillWidth: true
                            // **条目文字自带状态**（"视强云台 — 空闲"）：一拉开就把每台的
                            // 空闲 / 被谁占 / 未连接一次看全，不必先点中一条再去别处找。
                            model: page.task.gimbalLabels
                            Component.onCompleted: currentIndex = page.task.gimbalIndex
                            onActivated: page.task.gimbalIndex = currentIndex
                            Connections {
                                target: page.task
                                function onDevicesChanged() { gimbalBox.currentIndex = page.task.gimbalIndex }
                            }
                        }
                    }

                    Label { text: qsTr("采集卡（可多选）"); font.bold: true; Layout.topMargin: 4 }

                    Repeater {
                        model: page.task.cards
                        delegate: RowLayout {
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 6
                            CheckBox {
                                Layout.fillWidth: true
                                text: modelData.name
                                checked: modelData.picked
                                onToggled: page.task.setCardPicked(index, checked)
                            }
                            Label { text: modelData.status; color: palette.placeholderText }
                        }
                    }
                }

                // ── 波束计划 ──
                Section {
                    title: qsTr("波束计划")

                    // 提示词列比别处宽：「累积时间（s，各卡）」在默认的 120 下要被省略号吃掉。
                    // 同一块分区里几行共用一个宽度，左边才对得齐。
                    component PlanRow: ParamRow { labelWidth: 160 }

                    PlanRow { param: page.task.elevation }
                    // 单轴只有一束，那时第一行就叫"方位角"。**这是行为不是摆放**（见记忆里那条
                    // "摆放与行为是两回事"）：Widgets 版靠改 label 文字 + 藏行，这里各是一个绑定。
                    PlanRow {
                        param: page.task.azimuth1
                        labelText: page.fourAxis ? qsTr("世界方位角 1（°）") : qsTr("世界方位角（°）")
                    }
                    PlanRow { param: page.task.azimuth2; visible: page.fourAxis }
                    PlanRow { param: page.task.azimuth3; visible: page.fourAxis }
                    PlanRow { param: page.task.azimuth4; visible: page.fourAxis }
                    PlanRow { param: page.task.settle }
                    PlanRow { param: page.task.accum }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("点开始时生成斗集合，参数就定了；运行中改这里不影响本次，重新开始后生效。")
                        wrapMode: Text.Wrap
                        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
                        color: palette.placeholderText
                    }
                }

                // ── 落盘：本地 + 预上传（单独成文件只因为它长，见 SaveSection.qml）──
                SaveSection { task: page.task }

                // ── 运行控制 ──
                Section {
                    title: qsTr("运行控制")

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Button { Layout.fillWidth: true; text: qsTr("开始"); onClicked: page.task.start() }
                        Button { Layout.fillWidth: true; text: qsTr("停止"); onClicked: page.task.stop() }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("停止即立即停止：取消当前等待并放锁。")
                        wrapMode: Text.Wrap
                        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
                        color: palette.placeholderText
                    }
                }

                // 高度随内容走（环只有 50 条，见 LogSection.qml 头注）。
                LogSection { Layout.fillWidth: true; log: page.task.log }
            }
        }
    }
}
