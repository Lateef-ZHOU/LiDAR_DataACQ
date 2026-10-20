import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: fields
    required property var task
    FieldRow {
        labelWidth: 160
        label: qsTr("停稳等待（s）")
        IntField { Layout.fillWidth: true
                   minimum: fields.task.settleMin; maximum: fields.task.settleMax
                   value: fields.task.settle
                   onCommitted: function (v) { fields.task.settle = v } }
    }
    FieldRow {
        labelWidth: 160
        label: qsTr("累积时间（s，各卡）")
        IntField { Layout.fillWidth: true
                   minimum: fields.task.accumMin; maximum: fields.task.accumMax
                   value: fields.task.accum
                   onCommitted: function (v) { fields.task.accum = v } }
    }

    Label {
        Layout.fillWidth: true
        text: qsTr("开始时使用当前设置；运行中修改设置将在下次启动时生效。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
        color: palette.placeholderText
    }
}
