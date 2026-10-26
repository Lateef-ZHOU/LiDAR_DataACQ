import QtQuick
import Lidar.UI

// 采集卡族提供表单状态和控制区位置；官邸决定连接内容及型号控制扩展。
DeviceModule {
    id: root
    property Section connectionSection: null
    required property Section acquisitionSection
    required property var acquisitionParameters
    property int accum: root.acquisitionParameters.accumDefault
    property url saveDir: root.acquisitionParameters.saveDirDefault
    property bool save: false
    sections: [connectionSection, acquisitionSection].filter(item => item !== null)
}
