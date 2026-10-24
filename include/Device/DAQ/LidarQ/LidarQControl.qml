// 国耀卡协议参数下发；不提供独立采集测试或保存设置。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var device
    required property var settings
    title: qsTr("设备控制")

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        FieldRow {
            Layout.fillWidth: true
            label: qsTr("累积时间（s）")
            IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                       minimum: root.settings.acquisitionParameters.accumMin
                       maximum: root.settings.acquisitionParameters.accumMax
                       value: root.settings.accum
                       onCommitted: function (v) {
                           if (v === root.settings.accum) return
                           root.settings.accum = v
                           root.settings.logMessage(qsTr("累积时间（s）：%1").arg(v))
                       } }
        }
        Button {
            text: qsTr("下发")
            onClicked: {
                if (root.device.sendParams(root.settings.accum))
                    root.settings.logMessage(qsTr("已下发累积时间 %1 秒").arg(root.settings.accum))
            }
        }
    }
}
