import QtQuick

// 采集卡族：连接后统一放采集控制；型号内容在 DAQControl 内扩展。
DeviceModule {
    required property var acquisitionParameters
    required property var acquisitionTemplate
    controlTemplates: [acquisitionTemplate]
}
