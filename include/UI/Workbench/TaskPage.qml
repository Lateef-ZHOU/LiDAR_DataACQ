// 顶层任务页面：借用 TaskBase，装配官邸主区/计划区、公共设置、侧栏与日志。
// 官邸只交付内容模板，不创建本页、Rail 或 LogSection；plan 由本页创建并借给预览。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page

    // 宿主（Workbench.qml 的页 Loader）创建时注入
    required property var task

    required property var viewTemplate
    required property var planTemplate
    readonly property var plan: planLoader.item

    // ── 本页的最小宽度：主区 + 分隔线 + 右栏，三者相加 ──────────────────────────────
    // 窗口的 minimumWidth 读的就是它（Workbench.qml 逐页取 max）。**放在页面里而不是窗口里**：
    // 窗口不认识页面的布局，这个数只有本页算得出；写到窗口去就成了第二份账，改了这边忘那边。
    // 560 是估计值，处境同 DevicePage.chartMinWidth：眼下比标签栏窄，轮不到它顶住窗口。
    readonly property real mainMinWidth: 560
    readonly property real minimumPageWidth: mainMinWidth + 1 + rail.railWidth // 右栏定宽，数在 Rail 里

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ══ 主区：罗盘 | 计划表 + 运行 ══════════════════════════════════════
        Loader {
            id: viewLoader
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: page.mainMinWidth
            Layout.margins: 12
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

        // ══ 右栏：四块分区自上而下 + 日志垫底，整栏一起滚（Rail，与设备页共用）══════════
        Rail {
            id: rail
            logSource: page.task

            // ── 任务设置 ──
            Section {
                title: qsTr("任务设置")

                // 云台是一列单选（用户定）：与下面的采集卡同一种行形，两列并读时不必在"拉开才
                // 看得见"和"摊开就看得见"之间来回切。
                // **RadioButton 就是互斥版的勾选框**：同一个父项下 autoExclusive 默认为真，
                // 选中一台自动放掉上一台，不必自己记上次是谁。
                //
                // **checked 是 Qt 自己会写的量**（点一下就翻），照规矩不该绑（见 ValueField.qml 头注）。
                // 这里之所以能绑：`gimbals` 每次 devicesChanged 都是一张**新表**，Repeater 据此整列
                // 重建委托——点击之后的收口由重建代劳，用不着命令式回写，绑定也就没有被写断的机会。
                // 采集卡那一列同法。
                Label { text: qsTr("云台（单选）"); font.bold: true; Layout.topMargin: 4 }

                Repeater {
                    model: page.task.gimbals
                    delegate: RadioButton {
                        required property int index
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.name + " · " + modelData.subtitle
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
                        text: modelData.name + " · " + modelData.subtitle
                        checked: modelData.picked
                        onToggled: page.task.setCardPicked(index, checked)
                    }
                }
            }

            Loader {
                id: planLoader
                Layout.fillWidth: true
                Component.onCompleted: setSource(page.planTemplate.source, page.planTemplate.properties)
                // plan 由本页创建，只在装配预览时借出，不在 C++ 另存输入副本。
                onLoaded: viewLoader.setSource(page.viewTemplate.source,
                    Object.assign({}, page.viewTemplate.properties, { "plan": item }))
            }

            // ── 落盘：值与动作归 TaskBase，本页直接呈现本地保存设置 ──
            Section {
                title: qsTr("落盘")

                BoolField { text: qsTr("保存数据到本地"); value: page.task.save
                            onCommitted: function (v) { page.task.save = v } }
                PathField { title: qsTr("选择保存目录")
                            value: page.task.saveDir; text: page.task.saveDirText
                            onCommitted: function (dir) { page.task.saveDir = dir } }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("会话目录下还会按设备标识再分一层，多台设备同时采集不撞名。")
                    wrapMode: Text.Wrap
                    Layout.preferredWidth: 1
                    color: palette.placeholderText
                }
            }

            // ── 运行控制 ──
            Section {
                title: qsTr("运行控制")

                FieldRow {
                    labelWidth: 160
                    label: qsTr("停稳等待（s）")
                    IntField {
                        Layout.fillWidth: true
                        minimum: page.task.settleMin; maximum: page.task.settleMax
                        value: page.task.settle
                        onCommitted: function (v) { page.task.settle = v }
                    }
                }
                FieldRow {
                    labelWidth: 160
                    label: qsTr("累积时间（s，各卡）")
                    IntField {
                        Layout.fillWidth: true
                        minimum: page.task.accumMin; maximum: page.task.accumMax
                        value: page.task.accum
                        onCommitted: function (v) { page.task.accum = v }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("开始时使用当前设置；运行中修改设置将在下次启动时生效。")
                    wrapMode: Text.Wrap
                    Layout.preferredWidth: 1
                    color: palette.placeholderText
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        Layout.fillWidth: true; text: qsTr("开始")
                        enabled: planLoader.status === Loader.Ready
                        onClicked: page.task.start(page.plan.azimuths, page.plan.elevation)
                    }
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
        }
    }
}
