import QtQuick

// 采集卡族提供控制区位置与累积范围；采集统一从任务发起。
DeviceModule {
    id: root
    property Section connectionSection: null
    property Section acquisitionSection: null
    required property var acquisitionParameters
    sections: [connectionSection, acquisitionSection].filter(item => item !== null)
}
