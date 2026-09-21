// GimbalCalibration —— 云台族的「安装标定」一段：三个角 + 一句说明。
//
// **不是一块分区，是一段**：官邸的「设备控制」分区在末尾组合它进去（QML 的组合就是族层
// 往官邸那块里补内容的办法，对应 Widgets 版 GMBDevice::makeSections 里 control->addSubtitle 那几行）。
//
// **改动即设定，没有「设定」按钮**（2026-09-20 用户：实际用起来老是忘了按）。写不进
// （被占用 / 越界）由 applyMounting 记日志——与「UI 不做交互门控」一致：不禁控件，只拒并出声。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

ColumnLayout {
    id: root
    required property var device
    Layout.fillWidth: true
    spacing: 6

    Label {
        text: qsTr("安装标定")
        font.bold: true
        Layout.topMargin: 6
    }
    ParamRow { param: root.device.mountAzimuth }
    ParamRow { param: root.device.mountElevation }
    ParamRow { param: root.device.mountRoll }
    Label {
        text: qsTr("改动即生效，不必另按设定。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
}
