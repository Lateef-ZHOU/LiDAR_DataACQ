import QtQuick

// 云台族固定分区顺序；公共定位内容由 GimbalSection 实现。
DeviceModule {
    required property var positioningTemplate
    required property var modelControlTemplate
    controlTemplates: [positioningTemplate, modelControlTemplate]
}
