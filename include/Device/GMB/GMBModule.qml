import QtQuick

// 云台族固定分区顺序；公共定位内容由 GimbalSection 实现。
DeviceModule {
    id: root
    required property var positioningTemplate
    required property var modelControlTemplate
    controlTemplates: [positioningTemplate, modelControlTemplate]

    function worldHistory(begin, end) {
        const chart = root.mainView as AngleChartItem
        return chart ? chart.worldHistory(begin, end) : undefined
    }
}
