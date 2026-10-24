pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// 末端页面独持具体型号后端，在这里连接业务、图窗与控制分区。
DAQModule {
    id: root
    mainPages: [
        Page {
            title: qsTr("功率谱 3D")
            contentItem: SurfaceView {
                id: surface
                specification: internals.chartParameters.plotConfiguration
                Connections {
                    target: internals.device
                    function onSpecReady(values) { surface.updateSpectrum(values) }
                }
            }
        },
        Page {
            title: qsTr("风速 | CNR")
            contentItem: Wind2DView {
                id: wind
                specification: internals.chartParameters.plotConfiguration
                Connections {
                    target: internals.device
                    function onWsReady(values) { wind.updateWS(values) }
                    function onCnrReady(values) { wind.updateCNR(values) }
                }
            }
        },
        Page {
            title: qsTr("风羽图")
            contentItem: WindBarbItem {
                id: barb
                readonly property var spec: internals.chartParameters.plotConfiguration
                configuration: ({ heightBins: spec.rows, maxHeight: spec.rows * spec.gateSpacing,
                    windowSeconds: spec.barbWindow, columnSeconds: spec.barbColumn })
                Connections {
                    target: internals.device
                    function onProfileReady(profile) { barb.appendColumn(profile) }
                }
            }
        },
        Page {
            title: qsTr("风场真值")
            contentItem: WindBarbItem {
                id: truth
                objectName: "truthChart"
                configuration: internals.chartParameters.truthConfiguration
                Connections {
                    target: internals.device
                    function onTruthReady(profile) { truth.appendColumn(profile) }
                }
                Component.onCompleted: internals.device.publishTruth()
            }
        }
    ]
    connectionSection: SimCardField {
        device: internals.device
    }
    acquisitionParameters: internals.device.acquisitionParameters
    acquisitionSection: SimCardControl {
        device: internals.device
    }
    objectName: "SimCardModule"
    readonly property string name: internals.device.displayName
    readonly property string subtitle: internals.device.subtitle
    readonly property bool isOpen: internals.device.isOpen
    readonly property bool isLocked: internals.device.isLocked
    readonly property string status: internals.device.status

    function enlist(task): bool { return task.addCard(internals.device, root) }

    required property list<GMBModule> gimbals
    function worldHistory(gimbal, begin, end) {
        return gimbal && root.gimbals.includes(gimbal) ? gimbal.worldHistory(begin, end) : undefined
    }

    Component.onCompleted: {
        for (const gimbal of gimbals) gimbal.offerMount(internals.device)
    }

    function open(): bool { return internals.device.open() }
    signal configurationChanged()
    function applyConfiguration(field, detector, environment): void {
        const f = internals.device.field
        f.kind = ["uniform", "linearShear"].indexOf(field.kind)
        f.temporal = ["steady", "swing", "ramp", "gust"].indexOf(field.temporal)
        f.speed = field.speedMS
        f.direction = field.directionDeg
        f.vertical = field.verticalMS
        f.speedGain = field.speedGainMSPerKm
        f.directionGain = field.directionGainDegPerKm
        f.top = field.topM
        f.swingSpeed = field.swingSpeedMS
        f.swingDirection = field.swingDirectionDeg
        f.period = field.periodS
        f.rampSpeed = field.rampSpeedMS
        f.rampDirection = field.rampDirectionDeg
        f.rampDuration = field.rampDurationS
        f.gustSpeed = field.gustSpeedMS
        f.gustDirection = field.gustDirectionDeg
        f.gustScale = field.gustScaleS
        const d = internals.device
        d.cnrAt1km = detector.cnrAt1kmDb
        d.extinction = detector.extinctionDbPerKm
        d.overlapRange = detector.overlapRangeM
        d.floorCounts = detector.floorCounts
        d.peakWidth = detector.peakWidthBins
        d.seed = detector.seed
        d.lowC = detector.lowC
        d.highC = detector.highC
        d.dbPerDegBelow = detector.dbPerDegBelow
        d.dbPerDegAbove = detector.dbPerDegAbove
        d.temperature = environment.temperatureC
        // 同步记录完整配置；首次采样窗之前一定有配置后的场景快照。
        d.captureScene()
    }
    function configuration() {
        const d = internals.device, f = d.field
        return {
            field: { kind: ["uniform", "linearShear"][f.kind],
                temporal: ["steady", "swing", "ramp", "gust"][f.temporal],
                speedMS: f.speed, directionDeg: f.direction, verticalMS: f.vertical,
                speedGainMSPerKm: f.speedGain, directionGainDegPerKm: f.directionGain, topM: f.top,
                swingSpeedMS: f.swingSpeed, swingDirectionDeg: f.swingDirection, periodS: f.period,
                rampSpeedMS: f.rampSpeed, rampDirectionDeg: f.rampDirection, rampDurationS: f.rampDuration,
                gustSpeedMS: f.gustSpeed, gustDirectionDeg: f.gustDirection, gustScaleS: f.gustScale },
            detector: { cnrAt1kmDb: d.cnrAt1km, extinctionDbPerKm: d.extinction,
                overlapRangeM: d.overlapRange, floorCounts: d.floorCounts, peakWidthBins: d.peakWidth,
                seed: d.seed, lowC: d.lowC, highC: d.highC,
                dbPerDegBelow: d.dbPerDegBelow, dbPerDegAbove: d.dbPerDegAbove },
            environment: { temperatureC: d.temperature }
        }
    }
    Connections {
        target: internals.device
        function onSceneChanged(): void { root.configurationChanged() }
    }
    Connections {
        target: internals.device.field
        function onChanged(): void { root.configurationChanged() }
    }

    QtObject {
        id: internals
        readonly property var chartParameters: device.chartParameters()
        readonly property SimCardDevice device: DeviceQmlFactory.simCard(root)
    }
    Connections {
        target: internals.device.logSource
        function onLogMessage(text): void { root.logMessage(text) }
    }
}
