// 模块公共页面：装配业务主区、有序分区、侧栏与日志。
// 无 provider 时主区直接创建；有 provider 时其唯一实例作为 plan 借给主区和 consumer。
// 计划接线只识别这两个角色，不读取计划字段。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Item {
    id: page

    required property var logSource
    required property var viewTemplate
    required property var sectionTemplates
    required property real mainMinWidth
    required property real mainMargin

    QtObject {
        id: wiring
        readonly property bool needsPlan: page.sectionTemplates.some(section => section.planRole === "provider")
        property var plan: null
        onPlanChanged: {
            if (plan)
                viewHost.loadView()
        }
    }

    readonly property real minimumPageWidth: mainMinWidth + 1 + rail.railWidth
    readonly property alias mainView: viewHost.item

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Item {
            id: viewHost
            property Item item: null
            readonly property url source: page.viewTemplate.source
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: page.mainMinWidth
            Layout.margins: page.mainMargin

            function loadView(): void {
                // 主区只创建一次，参数封装在官邸提供的闭包内。
                if (item || (wiring.needsPlan && !wiring.plan))
                    return
                item = page.viewTemplate.create(viewHost, wiring.needsPlan ? { "plan": wiring.plan } : {})
                item.width = Qt.binding(() => viewHost.width)
                item.height = Qt.binding(() => viewHost.height)
            }
            Component.onCompleted: loadView()
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

        Rail {
            id: rail
            logSource: page.logSource

            Repeater {
                model: page.sectionTemplates
                delegate: Item {
                    id: sectionHost
                    required property var modelData
                    property Item item: null
                    readonly property url source: modelData.source
                    implicitHeight: item ? item.implicitHeight : 0
                    Layout.fillWidth: true

                    function loadSection(): void {
                        const consumesPlan = modelData.planRole === "consumer"
                        // 完成通知和 plan 就绪均可触发；已有实例不重建。
                        if (item || (consumesPlan && !wiring.plan))
                            return
                        item = modelData.create(sectionHost, consumesPlan ? { "plan": wiring.plan } : {})
                        item.width = Qt.binding(() => sectionHost.width)
                        if (modelData.planRole === "provider") wiring.plan = item
                    }

                    Component.onCompleted: loadSection()
                    Connections {
                        target: wiring
                        function onPlanChanged(): void {
                            if (sectionHost.modelData.planRole === "consumer")
                                sectionHost.loadSection()
                        }
                    }
                }
            }
        }
    }
}
