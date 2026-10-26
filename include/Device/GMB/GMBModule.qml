import QtQuick
import Lidar.UI
import Lidar.Charts

// 云台族约定定位区的位置；连接和型号控制可由官邸补充。
DeviceModule {
    id: root
    property Section connectionSection: null
    required property Section positioningSection
    property Section modelControlSection: null
    sections: [connectionSection, positioningSection, modelControlSection].filter(item => item !== null)

    // 定位协议不携速度的型号交空值；需要速度的官邸按次生成快照。
    function moveParameters() { return ({}) }

    // 现有云台把角度图放在首个子页；查询图表历史，不另存数据或图窗指针。
    function worldHistory(begin, end) {
        const chart = root.mainPages.length ? root.mainPages[0].contentItem as AngleChartItem : null
        return chart ? chart.worldHistory(begin, end) : undefined
    }
}
