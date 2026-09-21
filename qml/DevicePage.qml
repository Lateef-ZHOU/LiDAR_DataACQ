// DevicePage —— 一台设备的页面。Workbench/DevicePage.h 的 QML 对应物。
//
// 布局照旧：[ 图表（一张铺满，多张进标签页）| 右栏：设备交出来的分区 + 日志（整栏滚动）]
//
// **本页仍然不认识型号，也不认识族**：分区只是一串 .qml 的 URL（族层定套数、官邸填内容），
// 顶层 Repeater + Loader 摆；图表是一串 QQuickItem，从设备那里**借**来。
// 设备页不知道任务——这里只有本台设备自己的事。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Item {
    id: page

    // ── 宿主（QmlDevicePage）在创建时注入的四样 ──
    required property var device      // DeviceBase*：分区的 QML 按名读它的属性、调它的槽
    required property var log         // DeviceLog*
    required property var sectionUrls // list<url>
    required property var chartItems  // list<QQuickItem*>，**借来的**，本页不得删

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ── 左：图表 ──
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // 一张就铺满，不套标签页
            Item {
                id: soleChart
                anchors.fill: parent
                visible: page.chartItems.length === 1
                Component.onCompleted: if (page.chartItems.length === 1) adopt(page.chartItems[0], soleChart)
            }

            // 多张进标签页，标题取各图的 windowTitle（与 Widgets 版同一口径）
            ColumnLayout {
                anchors.fill: parent
                visible: page.chartItems.length > 1
                spacing: 0

                TabBar {
                    id: bar
                    Layout.fillWidth: true
                    Repeater {
                        model: page.chartItems.length > 1 ? page.chartItems : []
                        delegate: TabButton {
                            required property var modelData
                            text: modelData.windowTitle ?? ""
                        }
                    }
                }
                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: bar.currentIndex
                    Repeater {
                        model: page.chartItems.length > 1 ? page.chartItems : []
                        delegate: Item {
                            required property var modelData
                            Component.onCompleted: adopt(modelData, this)
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: palette.mid }

        // ── 右栏：分区自上而下 + 日志垫底，整栏一起滚 ──
        ScrollView {
            Layout.fillHeight: true
            Layout.preferredWidth: 400
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: parent.width
                spacing: 8

                Repeater {
                    model: page.sectionUrls
                    delegate: Loader {
                        required property url modelData
                        Layout.fillWidth: true
                        // required property 只能这么注入：先给初值再加载
                        Component.onCompleted: setSource(modelData, { "device": page.device })
                    }
                }

                LogSection { Layout.fillWidth: true; log: page.log }

                Item { Layout.fillHeight: true } // 垫底，把分区顶到上方
            }
        }
    }

    // 把借来的图表挂到 holder 上铺满。**只是换了 parent**：图表归设备持有，
    // 本页析构前由宿主 (QmlDevicePage) 摘还，否则 QML 的父子链会把设备的成员删掉。
    function adopt(chart, holder) {
        if (!chart || !holder)
            return
        chart.parent = holder
        chart.anchors.fill = holder
    }
}
