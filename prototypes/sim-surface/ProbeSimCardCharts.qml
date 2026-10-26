// 组件级夹具接收外部后端；使用生产子标签容器，实际官邸的接线另由 Workbench 验证。
pragma ComponentBehavior: Bound
import QtQuick
import Lidar.UI
import Lidar.Charts
import QtQuick.Controls

TabPane {
    id: root
    required property var device
    required property var truthConfiguration
    required property var plotConfiguration
    pages: [
        Page {
            title: qsTr("功率谱 3D")
            contentItem: SurfaceView {
                id: surface
                specification: root.plotConfiguration
                Connections {
                    target: root.device
                    function onSpecReady(values) { surface.updateSpectrum(values) }
                }
            }
        },
        Page {
            title: qsTr("风速 | CNR")
            contentItem: Wind2DView {
                id: wind
                specification: root.plotConfiguration
                Connections {
                    target: root.device
                    function onWsReady(values) { wind.updateWS(values) }
                    function onCnrReady(values) { wind.updateCNR(values) }
                }
            }
        },
        Page {
            title: qsTr("风羽图")
            contentItem: WindBarbItem {
                id: barb
                readonly property var spec: root.plotConfiguration
                configuration: ({ heightBins: spec.rows, maxHeight: spec.rows * spec.gateSpacing,
                    windowSeconds: spec.barbWindow, columnSeconds: spec.barbColumn })
                Connections {
                    target: root.device
                    function onProfileReady(profile) { barb.appendColumn(profile) }
                }
            }
        },
        Page {
            title: qsTr("风场真值")
            contentItem: WindBarbItem {
                id: truth
                objectName: "truthChart"
                configuration: root.truthConfiguration
                Connections {
                    target: root.device
                    function onTruthReady(profile) { truth.appendColumn(profile) }
                }
                Component.onCompleted: root.device.publishTruth()
            }
        }
    ]
}
