// 顶层任务页面：装配业务模板、侧栏与日志；不读取任务设置或计划字段。
// 计划对象由本页创建，仅借给预览与运行分区，不在装配层组装启动参数。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Item {
    id: page

    required property var logSource
    required property var viewTemplate
    required property var planTemplate
    required property var selectionTemplate
    required property var saveTemplate
    required property var runTemplate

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

            Loader {
                Layout.fillWidth: true
                Component.onCompleted: setSource(page.selectionTemplate.source, page.selectionTemplate.properties)
            }

            Loader {
                id: planLoader
                Layout.fillWidth: true
                Component.onCompleted: setSource(page.planTemplate.source, page.planTemplate.properties)
                onLoaded: {
                    viewLoader.setSource(page.viewTemplate.source,
                        Object.assign({}, page.viewTemplate.properties, { "plan": item }))
                    runLoader.setSource(page.runTemplate.source,
                        Object.assign({}, page.runTemplate.properties, { "plan": item }))
                }
            }

            Loader {
                Layout.fillWidth: true
                Component.onCompleted: setSource(page.saveTemplate.source, page.saveTemplate.properties)
            }

            Loader {
                id: runLoader
                Layout.fillWidth: true
            }
        }
    }
}
