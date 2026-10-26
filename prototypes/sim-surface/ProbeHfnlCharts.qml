// 组件级夹具接收外部后端；使用生产子标签容器，实际官邸的接线另由 Workbench 验证。
pragma ComponentBehavior: Bound
import QtQuick
import Lidar.UI
import Lidar.Charts
import QtQuick.Controls

TabPane {
    id: root
    required property var device
    required property var homPlotConfiguration
    required property var cdlPlotConfiguration
    pages: [
        Page {
            title: qsTr("HOM 功率谱 3D")
            contentItem: SurfaceView {
                id: homSurface
                specification: root.homPlotConfiguration
                Connections {
                    target: root.device
                    function onHomSpecReady(values) { homSurface.updateSpectrum(values) }
                }
            }
        },
        Page {
            title: qsTr("CDL 功率谱 3D")
            contentItem: SurfaceView {
                id: cdlSurface
                specification: root.cdlPlotConfiguration
                Connections {
                    target: root.device
                    function onCdlSpecReady(values) { cdlSurface.updateSpectrum(values) }
                }
            }
        },
        Page {
            title: qsTr("HOM 风速 | CNR")
            contentItem: Wind2DView {
                id: homWind
                specification: root.homPlotConfiguration
                Connections {
                    target: root.device
                    function onHomWSReady(values) { homWind.updateWS(values) }
                    function onHomCNRReady(values) { homWind.updateCNR(values) }
                }
            }
        },
        Page {
            title: qsTr("CDL 风速 | CNR")
            contentItem: Wind2DView {
                id: cdlWind
                specification: root.cdlPlotConfiguration
                Connections {
                    target: root.device
                    function onCdlWSReady(values) { cdlWind.updateWS(values) }
                    function onCdlCNRReady(values) { cdlWind.updateCNR(values) }
                }
            }
        },
        Page {
            title: qsTr("HOM 风羽图")
            contentItem: WindBarbItem {
                id: homBarb
                readonly property var spec: root.homPlotConfiguration
                configuration: ({ heightBins: spec.rows, maxHeight: spec.rows * spec.gateSpacing,
                    windowSeconds: spec.barbWindow, columnSeconds: spec.barbColumn })
                Connections {
                    target: root.device
                    function onHomProfileReady(profile) { homBarb.appendColumn(profile) }
                }
            }
        },
        Page {
            title: qsTr("CDL 风羽图")
            contentItem: WindBarbItem {
                id: cdlBarb
                readonly property var spec: root.cdlPlotConfiguration
                configuration: ({ heightBins: spec.rows, maxHeight: spec.rows * spec.gateSpacing,
                    windowSeconds: spec.barbWindow, columnSeconds: spec.barbColumn })
                Connections {
                    target: root.device
                    function onCdlProfileReady(profile) { cdlBarb.appendColumn(profile) }
                }
            }
        }
    ]
}
