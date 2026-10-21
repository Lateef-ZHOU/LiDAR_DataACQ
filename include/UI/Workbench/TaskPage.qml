// 顶层任务页面：按族层列表装配分区、侧栏与日志，不识别具体业务分区。
// provider 的实例就是唯一 plan；只借给预览和 consumer，不读取计划字段。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Item {
    id: page

    required property var logSource
    required property var viewTemplate
    required property var sectionTemplates

    QtObject {
        id: wiring
        property var plan: null
        onPlanChanged: {
            if (plan)
                viewLoader.setSource(page.viewTemplate.source,
                    Object.assign({}, page.viewTemplate.properties, { "plan": plan }))
        }
    }

    readonly property real mainMinWidth: 560
    readonly property real minimumPageWidth: mainMinWidth + 1 + rail.railWidth

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Loader {
            id: viewLoader
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: page.mainMinWidth
            Layout.margins: 12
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
