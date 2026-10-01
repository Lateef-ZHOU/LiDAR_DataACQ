// TaskPage —— 采集任务页。Workbench/TaskPage.h 那一半的皮（2026-09-22 迁 QML）。
//
// 布局与 Widgets 版一字不差：[ 波束罗盘 | 计划表 + 运行 ‖ 右栏：四块分区 + 日志垫底，整栏滚动 ]
//
// ============================================================
// 任务页的 QML 契约（C++ 侧见 include/Workbench/TaskPage.h，**这里是唯一事实源**）
//
//   参数（**全是普通属性**，2026-09-29 参数对象全族处决后）
//     elevation / azimuth1..4（读写，NOTIFY planChanged）+ elevationMin/Max、azimuthMin/Max（CONSTANT）
//     settle / accum（读写）+ 各自的 Min/Max（CONSTANT）
//     save（读写）    saveDir（读写，DirPicker 用）    log（DeviceLog*）
//
//   可选设备
//     shapeOptions  list<string>（CONSTANT）+ shape 读写下标
//     gimbals       list<{name, picked}> + pickGimbal(i)        互斥，一列单选
//     cards         list<{name, picked}> + setCardPicked(i, on)  可多选
//     两族同形、都不带状态文字（2026-10-01：本页不再维护设备状态，见 TaskPage.h 类注）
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
    // ⚠实验（2026-09-29）：理由同 DevicePage.chartMinWidth，原值 560。
    readonly property real mainMinWidth: 800
    readonly property real railWidth: 400    // 右栏：**定宽刚体**，见下
    readonly property real minimumPageWidth: mainMinWidth + 1 + railWidth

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
                        Layout.preferredWidth: 60 // 等宽平分只要求各列**彼此相等**，不要求谎称只要 10 像素——虚报会让上层算出的最小宽度偏小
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

                // ── 任务设置 ──
                Section {
                    title: qsTr("任务设置")

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 4

                        // ⚙改用共用的 ChoiceField（2026-10-01，全仓最后一个手搓的下拉）：
                        // 档位名字由 C++ 交（taskShapeNames），界面只认下标；
                        // 「currentIndex 不许绑定」那条纪律也不必在这儿再写一遍，壳里有。
                        Label { text: qsTr("类型"); Layout.preferredWidth: 120 }
                        ChoiceField {
                            Layout.fillWidth: true
                            model: page.task.shapeOptions
                            value: page.task.shape
                            onCommitted: function (i) { page.task.shape = i }
                        }
                    }

                    // ⚙云台从下拉框改成一列单选（2026-10-01 用户）：与下面的采集卡同一种行形，
                    // 两列并读时不必在"拉开才看得见"和"摊开就看得见"之间来回切。
                    // **RadioButton 就是互斥版的勾选框**：同一个父项下 autoExclusive 默认为真，
                    // 选中一台自动放掉上一台，不必自己记上次是谁。
                    //
                    // **checked 不写声明式绑定也不行、写了也不行**——它是 Qt 自己会写的量（点一下就翻），
                    // 绑定会被首次点击打断。这里之所以仍能绑：`gimbals` 每次 devicesChanged 都是一张**新表**，
                    // Repeater 据此整列重建委托，绑定跟着重建一次。采集卡那一列从来就这么走。
                    Label { text: qsTr("云台（单选）"); font.bold: true; Layout.topMargin: 4 }

                    Repeater {
                        model: page.task.gimbals
                        delegate: RadioButton {
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.name
                            checked: modelData.picked
                            onToggled: if (checked) page.task.pickGimbal(index)
                        }
                    }

                    Label { text: qsTr("采集卡（可多选）"); font.bold: true; Layout.topMargin: 4 }

                    Repeater {
                        model: page.task.cards
                        delegate: CheckBox {
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.name
                            checked: modelData.picked
                            onToggled: page.task.setCardPicked(index, checked)
                        }
                    }
                }

                // ── 波束计划 ──
                Section {
                    title: qsTr("波束计划")

                    // ⚙七个输入框已摊平（2026-09-29，参数对象全族收尾）。
                    // 提示词列比别处宽：「累积时间（s，各卡）」在默认的 120 下要被省略号吃掉。
                    // 同一块分区里几行共用一个宽度，左边才对得齐。
                    component PlanRow: FieldRow { labelWidth: 160 }

                    PlanRow {
                        label: qsTr("世界高度角（°）")
                        RealField { Layout.fillWidth: true
                                    minimum: page.task.elevationMin; maximum: page.task.elevationMax
                                    value: page.task.elevation
                                    onCommitted: function (v) { page.task.elevation = v } }
                    }
                    // 单轴只有一束，那时第一行就叫"方位角"。**这是行为不是摆放**（见记忆里那条
                    // "摆放与行为是两回事"）：Widgets 版靠改 label 文字 + 藏行，这里各是一个绑定。
                    PlanRow {
                        label: page.fourAxis ? qsTr("世界方位角 1（°）") : qsTr("世界方位角（°）")
                        RealField { Layout.fillWidth: true
                                    minimum: page.task.azimuthMin; maximum: page.task.azimuthMax
                                    value: page.task.azimuth1
                                    onCommitted: function (v) { page.task.azimuth1 = v } }
                    }
                    PlanRow {
                        label: qsTr("世界方位角 2（°）")
                        visible: page.fourAxis
                        RealField { Layout.fillWidth: true
                                    minimum: page.task.azimuthMin; maximum: page.task.azimuthMax
                                    value: page.task.azimuth2
                                    onCommitted: function (v) { page.task.azimuth2 = v } }
                    }
                    PlanRow {
                        label: qsTr("世界方位角 3（°）")
                        visible: page.fourAxis
                        RealField { Layout.fillWidth: true
                                    minimum: page.task.azimuthMin; maximum: page.task.azimuthMax
                                    value: page.task.azimuth3
                                    onCommitted: function (v) { page.task.azimuth3 = v } }
                    }
                    PlanRow {
                        label: qsTr("世界方位角 4（°）")
                        visible: page.fourAxis
                        RealField { Layout.fillWidth: true
                                    minimum: page.task.azimuthMin; maximum: page.task.azimuthMax
                                    value: page.task.azimuth4
                                    onCommitted: function (v) { page.task.azimuth4 = v } }
                    }
                    PlanRow {
                        label: qsTr("停稳等待（s）")
                        IntField { Layout.fillWidth: true
                                   minimum: page.task.settleMin; maximum: page.task.settleMax
                                   value: page.task.settle
                                   onCommitted: function (v) { page.task.settle = v } }
                    }
                    PlanRow {
                        label: qsTr("累积时间（s，各卡）")
                        IntField { Layout.fillWidth: true
                                   minimum: page.task.accumMin; maximum: page.task.accumMax
                                   value: page.task.accum
                                   onCommitted: function (v) { page.task.accum = v } }
                    }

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
