import QtQuick

// 采集卡族：连接后统一放采集控制；型号内容在 DAQControl 内扩展。
DeviceModule {
    id: root
    required property var acquisitionParameters
    required property var acquisitionTemplate
    // 官邸独持可编辑设置；控制分区重建不影响本台选择，启动时交后端快照。
    property int accum: root.acquisitionParameters.accumDefault
    property url saveDir: root.acquisitionParameters.saveDirDefault
    property bool save: false
    controlTemplates: [acquisitionTemplate]
}
