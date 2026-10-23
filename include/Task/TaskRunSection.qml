// 任务族业务分区：时间设置与启停；从同一个计划对象读取世界角并组装启动参数。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var task
    required property var plan
    required property int accumMin
    required property int accumMax
    title: qsTr("运行控制")

    FieldRow {
        labelWidth: 160
        label: qsTr("停稳等待（s）")
        IntField {
            Layout.fillWidth: true
            minimum: root.task.settleMin; maximum: root.task.settleMax
            value: root.task.settle
            onCommitted: function (v) { root.task.settle = v }
        }
    }
    FieldRow {
        labelWidth: 160
        label: qsTr("累积时间（s，各卡）")
        IntField {
            Layout.fillWidth: true
            minimum: root.accumMin; maximum: root.accumMax
            value: root.task.accum
            onCommitted: function (v) { root.task.accum = v }
        }
    }

    Label {
        Layout.fillWidth: true
        text: qsTr("开始时使用当前设置；运行中修改设置将在下次启动时生效。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        color: palette.placeholderText
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Button {
            Layout.fillWidth: true; text: qsTr("开始")
            enabled: !!root.plan
            onClicked: root.task.start(root.plan.azimuths, root.plan.elevation,
                                       root.task.gimbal ? root.task.gimbal.moveParameters() : {})
        }
        Button { Layout.fillWidth: true; text: qsTr("停止"); onClicked: root.task.stop() }
    }

    Label {
        Layout.fillWidth: true
        text: qsTr("停止即立即停止：取消当前等待并放锁。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
        color: palette.placeholderText
    }
}
