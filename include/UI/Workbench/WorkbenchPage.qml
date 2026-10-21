// 顶层公共页面：装配业务主区、有序分区、侧栏与日志。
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
                viewLoader.loadView()
        }
    }

    readonly property real minimumPageWidth: mainMinWidth + 1 + rail.railWidth

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Loader {
            id: viewLoader
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: page.mainMinWidth
            Layout.margins: page.mainMargin

            function loadView(): void {
                // 完成与计划就绪的先后均可；用 Loader 的 source 保证主区只创建一次。
                if (source.toString() !== "" || (wiring.needsPlan && !wiring.plan))
                    return
                setSource(page.viewTemplate.source, wiring.needsPlan
                    ? Object.assign({}, page.viewTemplate.properties, { "plan": wiring.plan })
                    : page.viewTemplate.properties)
            }
            Component.onCompleted: loadView()
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

        Rail {
            id: rail
            logSource: page.logSource

            Repeater {
                model: page.sectionTemplates
                delegate: Loader {
                    id: sectionLoader
                    required property var modelData
                    Layout.fillWidth: true

                    function loadSection(): void {
                        const consumesPlan = modelData.planRole === "consumer"
                        // 完成通知和 plan 就绪均可触发；已设置 source 的 Loader 不重建。
                        if (source.toString() !== "" || (consumesPlan && !wiring.plan))
                            return
                        setSource(modelData.source, consumesPlan
                            ? Object.assign({}, modelData.properties, { "plan": wiring.plan })
                            : modelData.properties)
                    }

                    Component.onCompleted: loadSection()
                    onLoaded: {
                        if (modelData.planRole === "provider")
                            wiring.plan = item
                    }
                    Connections {
                        target: wiring
                        function onPlanChanged(): void {
                            if (sectionLoader.modelData.planRole === "consumer")
                                sectionLoader.loadSection()
                        }
                    }
                }
            }
        }
    }
}
